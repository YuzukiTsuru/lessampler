/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/Neural/NeuralPolisher.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "Audio/Level.h"
#include "Audio/Resample.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Pitch/F0EstimatorFactory.h"
#include "Synthesis/Neural/MelSpectrogram.h"
#include "Synthesis/Neural/NeuralFeatures.h"
#include "Synthesis/Neural/NeuralModel.h"

namespace lessampler {

    namespace {

        /*
         * The F0 of a whole song. Estimators need memory for every frame at
         * once, so estimate between the cuts, with a second of context.
         */
        F0Track estimate_song(F0Estimator &estimator, std::span<const double> wave, std::span<const std::size_t> cuts,
                              const NeuralVocoderSpec &spec, const Config &configure) {
            if (cuts.size() <= 2) {
                return estimator.Estimate(wave, spec.sample_rate, configure);
            }
            const auto context = static_cast<std::size_t>(spec.sample_rate);
            const auto hop = static_cast<std::size_t>(spec.hop_size);
            F0Track song;
            for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
                const bool final_piece = i + 2 == cuts.size();
                const auto cut = cuts[i] * hop;
                const auto next = final_piece ? wave.size() : std::min(wave.size(), cuts[i + 1] * hop);
                // Start on a frame of the song, so the pieces share its grid.
                std::size_t first_frame = 0;
                std::size_t first = 0;
                double frame_samples = 0.0;
                if (i > 0) {
                    frame_samples = song.frame_period * 0.001 * spec.sample_rate;
                    first_frame = static_cast<std::size_t>(static_cast<double>(cut - std::min(cut, context)) / frame_samples);
                    first = static_cast<std::size_t>(std::lround(static_cast<double>(first_frame) * frame_samples));
                }
                const auto last = std::min(wave.size(), next + context);
                const auto piece = estimator.Estimate(wave.subspan(first, last - first), spec.sample_rate, configure);
                if (piece.f0.empty() || piece.frame_period <= 0.0) {
                    throw parameter_error("The F0 estimator returned no frames");
                }
                if (i == 0) {
                    song.frame_period = piece.frame_period;
                    frame_samples = song.frame_period * 0.001 * spec.sample_rate;
                }
                const auto end_frame = final_piece ? first_frame + piece.f0.size()
                                                   : static_cast<std::size_t>(static_cast<double>(next) / frame_samples);
                for (auto frame = song.f0.size(); frame < end_frame; ++frame) {
                    song.f0.push_back(piece.f0[std::min(frame - first_frame, piece.f0.size() - 1)]);
                }
            }
            return song;
        }

    }// namespace

    AudioBuffer PolishWithNeural(std::span<const double> samples, int sample_rate,
                                 const Config &configure) {
        if (samples.empty() || sample_rate <= 0) {
            throw parameter_error("The polish input is empty");
        }
        const auto resolved = ResolveF0EstimatorConfig(configure, configure.vocoder);
        if (resolved.neural_model_path.empty()) {
            throw parameter_error("--polish requires [neural] model_path in lessampler.less");
        }

        const auto &spec = resolved.neural_spec;
        auto model = LoadNeuralModel(resolved.neural_model_path, resolved.neural_threads, spec);

        std::vector<double> wave = Resample(samples, sample_rate, spec.sample_rate);
        if (wave.empty()) {
            throw parameter_error("The polish input is empty after resampling");
        }

        const MelSpectrogram extractor(spec);
        const auto mel = extractor.Extract(PadToHop(wave, spec.hop_size), spec.sample_rate, resolved.neural_target_rms);
        const auto frames = mel.size() / static_cast<std::size_t>(spec.mel_bins);
        if (frames == 0) {
            throw parameter_error("The polish input produced no feature frames");
        }

        if (*std::ranges::max_element(mel) < MelSilenceThreshold(spec)) {
            return {std::vector<double>(samples.size(), 0.0), sample_rate};
        }

        auto f0_estimator = CreateF0Estimator(resolved.f0_estimator, resolved);
        constexpr double shortest_seconds = 8.0;
        constexpr double longest_seconds = 20.0;
        const double frames_per_second = static_cast<double>(spec.sample_rate) / spec.hop_size;
        const auto cuts = QuietCuts(mel, static_cast<std::size_t>(spec.mel_bins),
                                    static_cast<std::size_t>(shortest_seconds * frames_per_second),
                                    static_cast<std::size_t>(longest_seconds * frames_per_second));
        const auto track = estimate_song(*f0_estimator, wave, cuts, spec, resolved);
        std::vector<float> f0;
        std::vector<float> uv;
        BuildMelF0Track(track, frames, f0, uv, spec);

        const bool any_voiced = std::ranges::any_of(uv, [](float value) { return value == 0.0f; });
        if (!any_voiced) {
            // Nothing periodic to re-render; leave the assembled mix untouched.
            return {std::vector<double>(samples.begin(), samples.end()), sample_rate};
        }

        LOG_INFO << "Neural polish: " + std::to_string(frames) + " frames";
        const auto neural = model->SynthesizeSong(mel, frames, f0, uv);
        if (neural.empty()) {
            throw parameter_error("The neural vocoder returned an empty waveform");
        }

        std::vector<double> output(neural.begin(), neural.end());
        const std::size_t target = wave.size();
        if (output.size() > target) {
            output.resize(target);
        } else if (output.size() < target) {
            output.resize(target, 0.0);
        }

        const double input_rms = RootMeanSquare(wave);
        const double output_rms = RootMeanSquare(output);
        if (output_rms > 1e-9 && input_rms > 1e-9) {
            const double gain = std::clamp(input_rms / output_rms, 0.05, 20.0);
            for (double &value: output) {
                value *= gain;
            }
        }

        if (sample_rate != spec.sample_rate) {
            output = Resample(output, spec.sample_rate, sample_rate);
        }

        if (output.size() > samples.size()) {
            output.resize(samples.size());
        } else if (output.size() < samples.size()) {
            output.resize(samples.size(), 0.0);
        }

        return {std::move(output), sample_rate};
    }

}// namespace lessampler
