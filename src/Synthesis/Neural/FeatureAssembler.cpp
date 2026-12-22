/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/Neural/FeatureAssembler.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "Assembly/JoinPlanner.h"
#include "Audio/Level.h"
#include "Audio/Resample.h"
#include "Audio/WavFile.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Core/Units.h"
#include "Pitch/F0EstimatorFactory.h"
#include "Synthesis/Neural/MelSpectrogram.h"
#include "Synthesis/Neural/NeuralFeatures.h"
#include "Synthesis/Neural/NeuralModel.h"

namespace lessampler {

    namespace {

        std::vector<double> read_model_rate(const std::filesystem::path &path, int model_rate) {
            auto data = WavFile::ReadMono(path);
            if (data.sample_rate == model_rate) {
                return std::move(data.samples);
            }
            return Resample(data.samples, data.sample_rate, model_rate);
        }

        struct NoteAudio {
            std::vector<double> samples;
            JoinNote note;
        };

        NoteAudio load_note(const TimelineNote &segment, int model_rate) {
            NoteAudio audio;
            audio.samples = read_model_rate(segment.input, model_rate);
            audio.note = JoinNote{audio.samples, MillisecondsToSamples(segment.position_ms, model_rate),
                                  MillisecondsToSamples(segment.skip_ms, model_rate),
                                  MillisecondsToSamples(segment.length_ms, model_rate), segment.envelope};
            return audio;
        }

        /*
         * Mel magnitudes of two notes add without phase, so their fade is
         * always the equal-gain one and the waveforms are not shifted.
         */
        std::optional<Join> plan_feature_join(const NoteAudio &outgoing, const NoteAudio &incoming, int model_rate) {
            auto join = PlanJoin(outgoing.note, incoming.note, model_rate);
            if (join) {
                join->fade_length += join->fade_start;
                join->fade_start = 0;
                join->shift = 0;
                join->similarity = 1.0;
            }
            return join;
        }

        std::vector<double> silence(std::size_t count) {
            return std::vector<double>(count, 0.0);
        }

    }// namespace

    AudioBuffer AssembleNeuralTimeline(std::span<const TimelineNote> segments, int sample_rate,
                                       double peak_limit, bool smooth_joins, const Config &configure) {
        if (segments.empty()) {
            throw parameter_error("The feature plan has no notes");
        }
        const auto resolved = ResolveF0EstimatorConfig(configure, configure.vocoder);
        if (resolved.neural_model_path.empty()) {
            throw parameter_error("Feature assembly requires [neural] model_path in lessampler.less");
        }
        const auto &spec = resolved.neural_spec;
        if (sample_rate <= 0) {
            sample_rate = spec.sample_rate;
        }

        double total_ms = 0.0;
        for (const auto &segment: segments) {
            total_ms = std::max(total_ms, segment.position_ms + std::max(0.0, segment.length_ms));
        }
        const auto total_samples = static_cast<std::size_t>(
                std::max<std::int64_t>(1, MillisecondsToSamples(total_ms, spec.sample_rate)));
        const auto max_frames = total_samples / static_cast<std::size_t>(spec.hop_size) + 3;

        std::vector<double> sum_mel(max_frames * static_cast<std::size_t>(spec.mel_bins), 0.0);
        std::vector<double> log_f0(max_frames, 0.0);
        std::vector<double> voiced_weight(max_frames, 0.0);
        std::vector<std::uint8_t> active(max_frames, 0);
        std::vector<double> reference(total_samples, 0.0);
        std::size_t last_frame = 0;
        bool any_active = false;

        auto model = LoadNeuralModel(resolved.neural_model_path, resolved.neural_threads, spec);
        const MelSpectrogram extractor(spec);
        // Mel is stored in the spec's log base; the assembly works in natural log.
        const double log_scale = spec.mel_base == MelBase::Log10 ? std::numbers::ln10 : 1.0;
        auto f0_estimator = CreateF0Estimator(resolved.f0_estimator, resolved);

        std::optional<Join> head;
        std::optional<NoteAudio> loaded;
        for (std::size_t index = 0; index < segments.size(); ++index) {
            const auto &segment = segments[index];
            const NoteAudio audio = loaded ? std::move(*loaded) : load_note(segment, spec.sample_rate);
            loaded.reset();
            const auto note_head = std::exchange(head, std::nullopt);
            if (smooth_joins && index + 1 < segments.size() && segments[index + 1].connected) {
                loaded = load_note(segments[index + 1], spec.sample_rate);
                head = plan_feature_join(audio, *loaded, spec.sample_rate);
            }
            const auto &resampled = audio.samples;
            if (resampled.empty()) {
                continue;
            }

            const auto skip = audio.note.offset;
            const auto length = audio.note.length;
            if (length <= 0) {
                continue;
            }

            std::vector<double> wave(static_cast<std::size_t>(length), 0.0);
            for (std::int64_t i = 0; i < length; ++i) {
                const auto source = skip + i;
                if (source >= 0 && static_cast<std::size_t>(source) < resampled.size()) {
                    wave[static_cast<std::size_t>(i)] = resampled[static_cast<std::size_t>(source)];
                }
            }

            auto position = audio.note.position;
            auto gains = JoinedGains(audio.note, note_head ? &*note_head : nullptr, head ? &*head : nullptr,
                                     spec.sample_rate);

            // Negative positions drop the head of the segment, matching the
            // wavtool's start<0 handling.
            if (position < 0) {
                const auto drop = static_cast<std::size_t>(-position);
                if (drop >= wave.size()) {
                    continue;
                }
                wave.erase(wave.begin(), wave.begin() + static_cast<std::ptrdiff_t>(drop));
                gains.erase(gains.begin(), gains.begin() + static_cast<std::ptrdiff_t>(drop));
                position = 0;
            }

            const auto start = static_cast<std::size_t>(position);
            for (std::size_t i = 0; i < wave.size(); ++i) {
                if (start + i < reference.size()) {
                    reference[start + i] += wave[i] * gains[i];
                }
            }

            // The global timeline is a hop grid. Delay the segment inside its
            // first frame so notes keep their sub-hop onset instead of being
            // pulled up to one hop early.
            const auto hop = static_cast<std::size_t>(spec.hop_size);
            const auto lead = start % hop;
            wave.insert(wave.begin(), lead, 0.0);
            gains.insert(gains.begin(), lead, gains.front());
            // At a joined edge the frames overlap the neighbouring note, so
            // measure them on audio rather than on the padding: whatever lies
            // around the segment in the render, or its mirror image.
            const auto rendered = [&](std::int64_t source) {
                return source >= 0 && static_cast<std::size_t>(source) < resampled.size()
                               ? resampled[static_cast<std::size_t>(source)]
                               : 0.0;
            };
            if (note_head) {
                for (std::size_t i = 0; i < lead; ++i) {
                    const auto distance = static_cast<std::int64_t>(lead - i);
                    wave[i] = rendered(skip >= distance ? skip - distance : skip + distance);
                }
            }
            const auto unpadded = wave.size();
            wave = PadToHop(wave, spec.hop_size);
            if (head) {
                for (std::size_t i = unpadded; i < wave.size(); ++i) {
                    wave[i] = rendered(skip + length + static_cast<std::int64_t>(i - unpadded));
                }
            }

            // Extract raw mel; a single global level shift is applied after
            // assembly so per-note dynamics are not flattened.
            const auto mel = extractor.Extract(wave, spec.sample_rate, 0.0);
            const auto frames = mel.size() / static_cast<std::size_t>(spec.mel_bins);
            if (frames == 0) {
                continue;
            }

            const auto track = f0_estimator->Estimate(wave, spec.sample_rate, resolved);
            std::vector<float> f0;
            std::vector<float> uv;
            BuildMelF0Track(track, frames, f0, uv, spec);

            const auto global_start = start / hop;
            for (std::size_t k = 0; k < frames; ++k) {
                const auto global_frame = global_start + k;
                if (global_frame >= max_frames) {
                    break;
                }
                const auto center = std::min(gains.size() - 1,
                                             k * static_cast<std::size_t>(spec.hop_size) +
                                                     static_cast<std::size_t>(spec.hop_size / 2));
                const double gain = std::clamp(gains[center], 0.0, 2.0);
                if (gain <= 1e-9) {
                    continue;
                }

                active[global_frame] = 1;
                any_active = true;
                last_frame = std::max(last_frame, global_frame);

                for (int bin = 0; bin < spec.mel_bins; ++bin) {
                    const auto mel_index = k * static_cast<std::size_t>(spec.mel_bins) + static_cast<std::size_t>(bin);
                    sum_mel[global_frame * static_cast<std::size_t>(spec.mel_bins) + static_cast<std::size_t>(bin)] +=
                            std::exp(static_cast<double>(mel[mel_index]) * log_scale) * gain;
                }

                if (uv[k] == 0.0f && f0[k] > 0.0f) {
                    log_f0[global_frame] += std::log(static_cast<double>(f0[k])) * gain;
                    voiced_weight[global_frame] += gain;
                }
            }

            LOG_DEBUG << "Feature segment: " + segment.input.filename().string() + " (" +
                                 std::to_string(frames) + " frames)";
        }

        if (!any_active) {
            return {silence(static_cast<std::size_t>(MillisecondsToSamples(total_ms, sample_rate))), sample_rate};
        }

        const double reference_active = ActiveRms(reference);
        // Only level-normalized vocoders such as NHVSing expect target_rms.
        const double global_shift = (spec.normalize_mel && reference_active > 1e-9 && resolved.neural_target_rms > 0.0)
                                            ? std::clamp(std::log(resolved.neural_target_rms / reference_active), -3.0, 3.0)
                                            : 0.0;
        LOG_INFO << std::format("Feature level shift: {:.3f} dB", global_shift * 8.685889638);

        const auto frames = last_frame + 1;
        std::vector<float> global_mel(frames * static_cast<std::size_t>(spec.mel_bins), static_cast<float>(std::log(1e-5) / log_scale));
        for (std::size_t frame = 0; frame < frames; ++frame) {
            for (int bin = 0; bin < spec.mel_bins; ++bin) {
                const auto index = frame * static_cast<std::size_t>(spec.mel_bins) + static_cast<std::size_t>(bin);
                if (sum_mel[index] > 0.0) {
                    global_mel[index] = static_cast<float>((std::log(std::max(sum_mel[index], 1e-5)) + global_shift) / log_scale);
                }
            }
        }

        std::vector<float> global_f0(frames, 0.0f);
        std::vector<float> global_uv(frames, 1.0f);
        bool any_voiced = false;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (voiced_weight[frame] > 0.0) {
                global_f0[frame] = static_cast<float>(std::exp(log_f0[frame] / voiced_weight[frame]));
                global_uv[frame] = 0.0f;
                any_voiced = true;
            }
        }
        if (!any_voiced) {
            return {silence(static_cast<std::size_t>(MillisecondsToSamples(total_ms, sample_rate))), sample_rate};
        }
        FillUnvoicedF0(global_f0, global_uv, frames);

        if (*std::ranges::max_element(global_mel) < MelSilenceThreshold(spec)) {
            return {silence(static_cast<std::size_t>(MillisecondsToSamples(total_ms, sample_rate))), sample_rate};
        }

        LOG_INFO << "Feature assembly: " + std::to_string(frames) + " frames, " +
                            std::to_string(segments.size()) + " segments";
        const auto neural = model->SynthesizeSong(global_mel, frames, global_f0, global_uv);
        if (neural.empty()) {
            throw parameter_error("The neural vocoder returned an empty waveform");
        }

        std::vector<double> output(neural.begin(), neural.end());
        if (output.size() > total_samples) {
            output.resize(total_samples);
        } else if (output.size() < total_samples) {
            output.resize(total_samples, 0.0);
        }

        const double reference_rms = RootMeanSquare(reference);
        const double output_rms = RootMeanSquare(output);
        LOG_INFO << std::format("Feature level: ref {:.6f}, out {:.6f}", reference_rms, output_rms);
        if (reference_rms > 1e-9 && output_rms > 1e-9) {
            const double gain = std::clamp(reference_rms / output_rms, 0.05, 20.0);
            LOG_INFO << std::format("Feature level gain: {:.6f}", gain);
            for (double &value: output) {
                value *= gain;
            }
        }

        if (peak_limit > 0.0) {
            const double peak = Peak(output);
            if (peak > peak_limit) {
                const double gain = peak_limit / peak;
                for (double &value: output) {
                    value *= gain;
                }
            }
        }

        if (sample_rate != spec.sample_rate) {
            output = Resample(output, spec.sample_rate, sample_rate);
        }
        const auto target_samples = static_cast<std::size_t>(
                std::max<std::int64_t>(1, MillisecondsToSamples(total_ms, sample_rate)));
        if (output.size() > target_samples) {
            output.resize(target_samples);
        } else if (output.size() < target_samples) {
            output.resize(target_samples, 0.0);
        }

        return {std::move(output), sample_rate};
    }

}// namespace lessampler
