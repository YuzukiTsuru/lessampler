/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/World/WorldTransform.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <numbers>
#include <utility>
#include <vector>

#include "Core/Error.h"
#include "Core/Log.h"
#include "Synthesis/UtauTimeMap.h"

namespace lessampler {

    namespace {

        // 0 below low, 1 above high, with zero slope at both ends.
        double smooth_ramp(double value, double low, double high) {
            const double x = std::clamp((value - low) / (high - low), 0.0, 1.0);
            return x * x * (3.0 - 2.0 * x);
        }

        // What an octave down does to the envelope of a voice. A recording has
        // nothing below its own pitch, so a lowered note lacks the strong low
        // harmonics of a real low voice and keeps the brightness of the high
        // one. Measured on samples recorded at F4 and sung at A3 against the
        // same sounds recorded at A3: three quarters of the difference in the
        // bass, and less than half in the treble, where voices vary more.
        struct TimbrePoint {
            double frequency;
            double db;
        };
        constexpr std::array<TimbrePoint, 7> kOctaveDown{{{300.0, 11.0},
                                                          {440.0, 9.0},
                                                          {700.0, 0.0},
                                                          {1250.0, -2.0},
                                                          {2000.0, -2.5},
                                                          {3200.0, -4.0},
                                                          {5000.0, -5.0}}};

        // Power gain exponent per bin: the gain is exp(octaves * exponent).
        std::vector<double> octave_down_exponents(std::size_t bins, double bin_hz) {
            std::vector<double> exponents(bins);
            for (std::size_t j = 0; j < bins; ++j) {
                const double frequency = static_cast<double>(j) * bin_hz;
                double db = kOctaveDown.back().db;
                if (frequency <= kOctaveDown.front().frequency) {
                    db = kOctaveDown.front().db;
                } else if (frequency < kOctaveDown.back().frequency) {
                    std::size_t k = 1;
                    while (frequency > kOctaveDown[k].frequency) {
                        ++k;
                    }
                    const auto &low = kOctaveDown[k - 1];
                    const auto &high = kOctaveDown[k];
                    db = std::lerp(low.db, high.db,
                                   std::log(frequency / low.frequency) / std::log(high.frequency / low.frequency));
                }
                exponents[j] = db * std::numbers::ln10 / 10.0;
            }
            return exponents;
        }

    }// namespace

    WorldModel TransformWorld(const WorldModel &source, const NoteParams &params) {
        std::vector<double> f0 = source.f0;
        CenterF0(f0, params.target_f0);
        const double source_mean_f0 = SteadyMeanF0(source.f0);

        if (params.required_frame <= 0) {
            throw parameter_error("The target audio frame length is 0");
        }
        if (params.pitch_step <= 0) {
            throw parameter_error("The pitch step must be greater than zero");
        }
        if (f0.empty() || source.w_length <= 0) {
            throw parameter_error("The audio model is empty");
        }
        if (source.spectrogram.rows() != f0.size() || source.aperiodicity.rows() != f0.size()) {
            throw parameter_error("The audio model frames are inconsistent");
        }
        if (params.pitch_bend.size() < 2) {
            throw parameter_error("The pitch bend data is too short");
        }

        const auto input_frames = f0.size();
        const auto last_input_frame = input_frames - 1;
        const auto output_frames = static_cast<std::size_t>(params.required_frame);
        const auto w_length = static_cast<std::size_t>(source.w_length);

        if (source.spectrogram.cols() < w_length || source.aperiodicity.cols() < w_length) {
            throw parameter_error("The audio model rows are shorter than w_length");
        }

        WorldModel target;
        target.f0.assign(output_frames, 0.0);
        target.spectrogram.assign(output_frames, w_length, 0.0);
        target.aperiodicity.assign(output_frames, w_length, 0.0);
        target.x_length = source.x_length;
        target.w_length = source.w_length;
        target.fs = source.fs;
        target.frame_period = source.frame_period;
        target.fft_size = source.fft_size;

        double avg_freq = SteadyMeanF0(f0);
        if (!(avg_freq > 0.0)) {
            avg_freq = params.target_f0 > 0.0 ? params.target_f0 : 1.0;
        }
        LOG_DEBUG << std::format("Get Stretch Paras, AVG: {}", avg_freq);

        // A first rule-based variance layer. High notes that were shifted up
        // from a lower sample get more harmonic energy, less noise and a
        // little low-harmonic tension; noisy samples get their aperiodic part
        // reduced. Both rules fade in, so two notes on either side of a limit
        // do not differ in timbre. Below the ramps the model stays bit-exact.
        const double pitch_ratio = source_mean_f0 > 0.0 && params.target_f0 > 0.0
                                           ? params.target_f0 / source_mean_f0
                                           : 1.0;
        const double raised = smooth_ramp(12.0 * std::log2(pitch_ratio), 2.0, 8.0);
        double ap_sum = 0.0;
        std::size_t ap_count = 0;
        for (std::size_t i = 0; i < source.f0.size(); ++i) {
            if (source.f0[i] <= 0.0) {
                continue;
            }
            for (double value: source.aperiodicity[i]) {
                ap_sum += value;
                ++ap_count;
            }
        }
        const double mean_ap = ap_count > 0 ? ap_sum / static_cast<double>(ap_count) : 0.0;
        const double noisy = smooth_ramp(mean_ap, 0.5, 0.7);
        const double voicing_db = 1.5 * raised;
        const double breathiness_db = -1.5 * raised - 2.0 * noisy;
        const double tension = 0.15 * raised;
        const double voicing_gain = std::pow(10.0, voicing_db / 20.0);
        const double breathiness_gain = std::pow(10.0, breathiness_db / 20.0);
        const bool style_active = raised > 0.0 || noisy > 0.0;
        const double bin_hz = source.fft_size > 0
                                      ? static_cast<double>(source.fs) / static_cast<double>(source.fft_size)
                                      : 0.0;
        const auto octave_down = octave_down_exponents(w_length, bin_hz);
        const std::size_t voice_bins =
                bin_hz > 0.0 ? std::clamp<std::size_t>(static_cast<std::size_t>(1500.0 / bin_hz), 1, w_length) : 1;
        const double note_duration_ms = static_cast<double>(output_frames) * source.frame_period;

        for (std::size_t i = 0; i < output_frames; ++i) {
            const double out_sample_index = source.frame_period * static_cast<double>(i);
            const auto [sp_trans_index, sp_next_index, sp_fraction] =
                    LocateFrame(SourceTimeMs(params, out_sample_index), source.frame_period, input_frames);

            double temp_f0 = f0[sp_trans_index];
            if (sp_trans_index < last_input_frame) {
                double next_f0 = f0[sp_next_index];
                if (temp_f0 != 0.0 || next_f0 != 0.0) {
                    if (temp_f0 == 0.0) {
                        temp_f0 = avg_freq;
                    }
                    if (next_f0 == 0.0) {
                        next_f0 = avg_freq;
                    }
                    temp_f0 = temp_f0 * (1.0 - sp_fraction) + next_f0 * sp_fraction;
                }
            }

            const double pitch_bend = PitchBendCents(params, out_sample_index, source.fs);
            const double pitch_base = params.target_f0 * std::pow(2.0, pitch_bend / 1200.0);
            const double modulation_reference = params.target_f0 > 0.0 ? params.target_f0 : avg_freq;
            if (temp_f0 <= 0.0 || !(modulation_reference > 0.0)) {
                // Unvoiced source frame. pow(0, 0) would otherwise turn it
                // into a target-pitch voiced frame when modulation is zero.
                target.f0[i] = 0.0;
            } else {
                target.f0[i] = pitch_base *
                               std::pow(temp_f0 / modulation_reference, params.modulation * 0.01);
            }

            auto output_row = target.spectrogram[i];
            const auto current_row = source.spectrogram[sp_trans_index];
            const auto next_row = source.spectrogram[sp_next_index];
            for (std::size_t j = 0; j < w_length; ++j) {
                output_row[j] = current_row[j] * (1.0 - sp_fraction) + next_row[j] * sp_fraction;
            }

            // Interpolate aperiodicity like the spectral envelope. Copying the
            // nearest frame makes the noise texture jump during time stretch.
            auto output_ap = target.aperiodicity[i];
            const auto current_ap = source.aperiodicity[sp_trans_index];
            const auto next_ap = source.aperiodicity[sp_next_index];
            for (std::size_t j = 0; j < w_length; ++j) {
                output_ap[j] = current_ap[j] * (1.0 - sp_fraction) + next_ap[j] * sp_fraction;
            }

            // Follow the pitch of this moment, so glides change the timbre
            // smoothly. Consonants without voice keep their sound.
            const double lowered = target.f0[i] > 0.0 && source_mean_f0 > 0.0
                                           ? std::clamp(std::log2(source_mean_f0 / target.f0[i]), 0.0, 1.0)
                                           : 0.0;
            if (lowered > 0.0) {
                double noise = 0.0;
                for (std::size_t j = 0; j < voice_bins; ++j) {
                    noise += output_ap[j];
                }
                const double voice = std::clamp(1.0 - noise / static_cast<double>(voice_bins), 0.0, 1.0);
                const double amount = lowered * smooth_ramp(voice, 0.1, 0.6);
                for (std::size_t j = 0; j < w_length; ++j) {
                    output_row[j] *= std::exp(amount * octave_down[j]);
                }
            }

            // Clear and cry are spectral voice colors layered on top of the
            // rule-based variance above. Growl is a post-synthesis shaper, so
            // a growl-only note leaves the WORLD model untouched.
            const StyleWeights weights = StyleAt(params.style, out_sample_index, note_duration_ms);
            const bool spectral_style = weights.clear > 0.0 || weights.cry > 0.0;
            if (style_active || spectral_style) {
                const double frame_voicing_gain = spectral_style
                                                          ? voicing_gain * std::pow(10.0, (0.5 * weights.clear + 1.0 * weights.cry) / 20.0)
                                                          : voicing_gain;
                const double frame_breathiness_gain = spectral_style
                                                              ? breathiness_gain * std::pow(10.0, (-6.0 * weights.clear + 0.5 * weights.cry) / 20.0)
                                                              : breathiness_gain;
                const double frame_tension = spectral_style
                                                     ? tension * (1.0 - 0.5 * weights.clear) + 0.25 * weights.cry
                                                     : tension;
                for (std::size_t j = 0; j < w_length; ++j) {
                    const double aperiodicity = std::clamp(output_ap[j], 0.0, 0.999999);
                    double harmonic = output_row[j] * (1.0 - aperiodicity) * frame_voicing_gain;
                    double noise = output_row[j] * aperiodicity * frame_breathiness_gain;
                    if (frame_tension > 0.0 && source.fft_size > 0) {
                        const double frequency = static_cast<double>(j) * static_cast<double>(source.fs) /
                                                 static_cast<double>(source.fft_size);
                        harmonic *= 1.0 + frame_tension * std::max(0.0, 1.0 - frequency / 2000.0);
                    }
                    const double power = harmonic + noise;
                    output_row[j] = power;
                    output_ap[j] = power > 1e-12 ? std::clamp(noise / power, 0.0, 0.999) : 0.0;
                }
            }
        }

#if defined(DEBUG_MODE) && defined(LESSAMPLER_DUMP_DATA)
        std::ofstream out(params.output_file_name + ".log", std::ios::out | std::ios::app);
        out << std::format("AVG FREQ: {}\nTrans F0 Length: {}\n", avg_freq, target.f0.size());
        out << "Original F0: \n";
        for (double value: f0) {
            out << value << " ";
        }
        out << "\nTransd F0: \n";
        for (double value: target.f0) {
            out << value << " ";
        }
        out << "\n";
#endif
        return target;
    }

}// namespace lessampler
