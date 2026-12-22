/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/Neural/NeuralFrontend.h"

#include <algorithm>
#include <cmath>
#include <span>

#include "Audio/Resample.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "Pitch/F0Track.h"
#include "Synthesis/Neural/MelSpectrogram.h"
#include "Synthesis/Neural/NeuralFeatures.h"
#include "Synthesis/UtauTimeMap.h"
#include "Synthesis/World/WorldSynthesizer.h"
#include "Synthesis/World/WorldTransform.h"

namespace lessampler {

    namespace {

        // WORLD keeps a positive F0 after the UTAU transform, so voicing comes
        // from the mean aperiodicity below 4 kHz instead.
        constexpr double kVoicingLimit = 0.5;

        double low_band_aperiodicity(const Matrix &aperiodicity, std::size_t frame, int fs, int fft_size) {
            if (aperiodicity.rows() == 0 || aperiodicity.cols() == 0 || fs <= 0 || fft_size <= 0) {
                return 0.0;
            }
            const auto bins = std::min<std::size_t>(
                    aperiodicity.cols(),
                    std::max<std::size_t>(1, static_cast<std::size_t>(
                                                     4000.0 * static_cast<double>(fft_size) / static_cast<double>(fs))));
            const auto row = std::min(frame, aperiodicity.rows() - 1);
            double sum = 0.0;
            for (std::size_t bin = 0; bin < bins; ++bin) {
                sum += aperiodicity[row][bin];
            }
            return sum / static_cast<double>(bins);
        }

        // Unvoiced frames become zero, the F0Track convention.
        F0Track voiced_track(const WorldModel &model) {
            F0Track track;
            track.frame_period = model.frame_period;
            track.f0 = model.f0;
            for (std::size_t i = 0; i < track.f0.size(); ++i) {
                if (low_band_aperiodicity(model.aperiodicity, i, model.fs, model.fft_size) > kVoicingLimit) {
                    track.f0[i] = 0.0;
                }
            }
            return track;
        }

        double average_source_f0(std::span<const double> f0) {
            double sum = 0.0;
            std::size_t count = 0;
            for (double value: f0) {
                if (value >= 55.0 && value <= 1200.0) {
                    sum += value;
                    ++count;
                }
            }
            return count > 0 ? sum / static_cast<double>(count) : 0.0;
        }

        // Two neighbouring entries of a track and the blend between them.
        struct Interpolation {
            std::size_t left = 0;
            std::size_t right = 0;
            double fraction = 0.0;
        };

        // count must be positive.
        Interpolation interpolate_at(double position, std::size_t count) {
            const double clamped = std::clamp(position, 0.0, static_cast<double>(count) - 1.0);
            Interpolation result;
            result.left = static_cast<std::size_t>(std::floor(clamped));
            result.right = std::min(result.left + 1, count - 1);
            result.fraction = clamped - static_cast<double>(result.left);
            return result;
        }

        void copy_mel_frame(std::span<const float> source, const Interpolation &at, std::size_t bins,
                            std::span<float> target) {
            for (std::size_t bin = 0; bin < bins; ++bin) {
                target[bin] = source[at.left * bins + bin] * static_cast<float>(1.0 - at.fraction) +
                              source[at.right * bins + bin] * static_cast<float>(at.fraction);
            }
        }

        double hop_milliseconds(const NeuralVocoderSpec &spec) {
            return static_cast<double>(spec.hop_size) * 1000.0 / static_cast<double>(spec.sample_rate);
        }

        std::size_t frames_for(const NoteParams &params, int sample_rate, const NeuralVocoderSpec &spec) {
            const double duration_ms = static_cast<double>(params.output_samples) * 1000.0 /
                                       static_cast<double>(sample_rate);
            return static_cast<std::size_t>(std::ceil(duration_ms / hop_milliseconds(spec))) + 1;
        }

        double positive_frame_period(const WorldModel &model) {
            return model.frame_period > 0.0 ? model.frame_period : 5.0;
        }

        /*
         * Note F0 and voicing for the source frontends, computed from the
         * untransformed analysis. blend_f0 interpolates the source contour
         * between analysis frames instead of holding the left one.
         */
        void build_note_f0(const WorldModel &model, const NeuralVocoderSpec &spec, const NoteParams &params,
                           bool blend_f0, NeuralFeatures &features) {
            features.f0.assign(features.frames, 0.0f);
            features.uv.assign(features.frames, 1.0f);
            const double hop_ms = hop_milliseconds(spec);
            const double source_mean_f0 = average_source_f0(model.f0);
            const double reference = source_mean_f0 > 0.0 ? source_mean_f0 : params.target_f0;
            const double frame_period = positive_frame_period(model);

            for (std::size_t frame = 0; frame < features.frames; ++frame) {
                const double output_ms = (static_cast<double>(frame) + 0.5) * hop_ms;
                const double input_ms = std::max(0.0, SourceTimeMs(params, output_ms));

                Interpolation at;
                double source_f0 = 0.0;
                if (!model.f0.empty()) {
                    at = interpolate_at(input_ms / frame_period, model.f0.size());
                    source_f0 = model.f0[at.left];
                    if (blend_f0 && at.fraction > 0.0 && at.left != at.right) {
                        const double next = model.f0[at.right];
                        if (source_f0 > 0.0 && next > 0.0) {
                            source_f0 = source_f0 * (1.0 - at.fraction) + next * at.fraction;
                        } else if (source_f0 <= 0.0) {
                            source_f0 = next;
                        }
                    }
                }

                const double bend = PitchBendCents(params, output_ms, model.fs);
                double target = params.target_f0 * std::pow(2.0, bend / 1200.0);
                if (params.modulation != 0 && reference > 0.0 && source_f0 > 0.0) {
                    target *= std::pow(source_f0 / reference, static_cast<double>(params.modulation) * 0.01);
                }
                features.f0[frame] = static_cast<float>(std::clamp(target, spec.f0_min, spec.f0_max));

                const bool voiced = source_f0 > 0.0 &&
                                    low_band_aperiodicity(model.aperiodicity, at.left, model.fs, model.fft_size) <=
                                            kVoicingLimit;
                features.uv[frame] = voiced ? 0.0f : 1.0f;
            }
        }

        void extract_mel(const NeuralSource &source, std::span<const double> samples, int sample_rate,
                         NeuralFeatures &features) {
            const auto &spec = source.spec;
            const auto audio = PadToHop(Resample(samples, sample_rate, spec.sample_rate), spec.hop_size);
            features.mel = MelSpectrogram(spec).Extract(audio, spec.sample_rate, source.target_rms);
            features.frames = features.mel.size() / static_cast<std::size_t>(spec.mel_bins);
        }

        NeuralFeatures world_features(const NeuralSource &source, const WorldModel &model, const NoteParams &params) {
            // Rendering the transformed model gives the vocoder a waveform with
            // the feature statistics it was trained on.
            const auto transformed = TransformWorld(model, params);
            const auto audio = SynthesizeWorld(transformed, params.output_samples);
            NeuralFeatures features;
            extract_mel(source, audio, transformed.fs, features);
            BuildMelF0Track(voiced_track(transformed), features.frames, features.f0, features.uv, source.spec);
            return features;
        }

        NeuralFeatures world_spectral_features(const NeuralSource &source, const WorldModel &model,
                                               const NoteParams &params) {
            const auto &spec = source.spec;
            const auto transformed = TransformWorld(model, params);
            const auto bins = static_cast<std::size_t>(spec.mel_bins);
            const auto source_frames = transformed.spectrogram.rows();

            NeuralFeatures features;
            features.frames = frames_for(params, model.fs, spec);
            features.mel.assign(features.frames * bins, 0.0f);
            features.f0.assign(features.frames, 0.0f);
            features.uv.assign(features.frames, 1.0f);
            if (source_frames == 0 || transformed.w_length <= 0) {
                return features;
            }

            const auto source_mel = MelSpectrogram(spec).ExtractPower(transformed.spectrogram.values(), source_frames,
                                                                      static_cast<std::size_t>(transformed.w_length));
            const double hop_ms = hop_milliseconds(spec);
            const double frame_period = positive_frame_period(transformed);
            for (std::size_t frame = 0; frame < features.frames; ++frame) {
                const double position = (static_cast<double>(frame) + 0.5) * hop_ms / frame_period;
                copy_mel_frame(source_mel, interpolate_at(position, source_frames), bins,
                               std::span(features.mel).subspan(frame * bins, bins));

                Interpolation at;
                double f0 = 0.0;
                if (!transformed.f0.empty()) {
                    at = interpolate_at(position, transformed.f0.size());
                    f0 = transformed.f0[at.left] * (1.0 - at.fraction) + transformed.f0[at.right] * at.fraction;
                }
                features.f0[frame] = static_cast<float>(std::clamp(f0, spec.f0_min, spec.f0_max));
                const bool voiced = f0 > 0.0 && low_band_aperiodicity(transformed.aperiodicity, at.left, transformed.fs,
                                                                      transformed.fft_size) <= kVoicingLimit;
                features.uv[frame] = voiced ? 0.0f : 1.0f;
            }
            return features;
        }

        NeuralFeatures source_mel_features(const NeuralSource &source, const WorldModel &model,
                                           const NoteParams &params) {
            const auto &spec = source.spec;
            if (source.mel.empty() || source.mel_frames == 0) {
                throw parameter_error("Source-mel frontend has no source features");
            }
            const auto bins = static_cast<std::size_t>(spec.mel_bins);
            const double hop_ms = hop_milliseconds(spec);

            NeuralFeatures features;
            features.frames = frames_for(params, model.fs, spec);
            features.mel.assign(features.frames * bins, 0.0f);
            for (std::size_t frame = 0; frame < features.frames; ++frame) {
                const double output_ms = (static_cast<double>(frame) + 0.5) * hop_ms;
                const double input_ms = std::max(0.0, SourceTimeMs(params, output_ms));
                copy_mel_frame(source.mel, interpolate_at(input_ms / source.mel_hop_ms - 0.5, source.mel_frames), bins,
                               std::span(features.mel).subspan(frame * bins, bins));
            }
            build_note_f0(model, spec, params, true, features);
            return features;
        }

        NeuralFeatures source_wave_features(const NeuralSource &source, const WorldModel &model,
                                            const NoteParams &params) {
            if (source.samples.empty()) {
                throw parameter_error("Source-wave frontend has no source samples");
            }
            std::vector<double> warped(static_cast<std::size_t>(params.output_samples), 0.0);
            for (std::size_t i = 0; i < warped.size(); ++i) {
                const double output_ms = static_cast<double>(i) * 1000.0 / static_cast<double>(model.fs);
                const double input_ms = std::max(0.0, SourceTimeMs(params, output_ms));
                const auto at = interpolate_at(input_ms * 0.001 * static_cast<double>(model.fs), source.samples.size());
                warped[i] = source.samples[at.left] * (1.0 - at.fraction) + source.samples[at.right] * at.fraction;
            }
            NeuralFeatures features;
            extract_mel(source, warped, model.fs, features);
            build_note_f0(model, source.spec, params, false, features);
            return features;
        }

    }// namespace

    NeuralSource PrepareNeuralSource(const SampleSource &sample, const Config &configure) {
        NeuralSource source;
        source.frontend = configure.neural_frontend;
        source.spec = configure.neural_spec;
        source.target_rms = configure.neural_target_rms;
        if (source.frontend != NeuralFrontendKind::source_wave && source.frontend != NeuralFrontendKind::source_mel) {
            return source;
        }

        const auto raw = sample.samples();
        if (raw.empty()) {
            throw parameter_error("Empty audio input");
        }
        std::vector<double> samples(raw.begin(), raw.end());
        if (source.frontend == NeuralFrontendKind::source_wave) {
            source.samples = std::move(samples);
            return source;
        }

        const double peak = std::abs(*std::ranges::max_element(samples, {}, [](double value) { return std::abs(value); }));
        if (peak > 0.5) {
            const double scale = 0.5 / peak;
            for (double &value: samples) {
                value *= scale;
            }
        }
        auto mel_spec = source.spec;
        mel_spec.hop_size = configure.neural_source_hop;
        source.mel = MelSpectrogram(mel_spec).Extract(samples, sample.info().sample_rate, source.target_rms);
        source.mel_frames = source.mel.size() / static_cast<std::size_t>(source.spec.mel_bins);
        source.mel_hop_ms = configure.neural_source_hop * 1000.0 / static_cast<double>(source.spec.sample_rate);
        return source;
    }

    NeuralFeatures BuildNeuralFeatures(const NeuralSource &source, const WorldModel &model, const NoteParams &params) {
        switch (source.frontend) {
            case NeuralFrontendKind::source_wave:
                return source_wave_features(source, model, params);
            case NeuralFrontendKind::source_mel:
                return source_mel_features(source, model, params);
            case NeuralFrontendKind::world_spectral:
                return world_spectral_features(source, model, params);
            case NeuralFrontendKind::world:
                break;
        }
        return world_features(source, model, params);
    }

}// namespace lessampler
