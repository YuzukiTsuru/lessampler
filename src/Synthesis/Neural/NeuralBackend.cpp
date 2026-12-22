/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/Neural/NeuralBackend.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "Audio/Resample.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "Pitch/F0EstimatorFactory.h"
#include "Synthesis/Neural/NeuralFeatures.h"
#include "Synthesis/Neural/NeuralFrontend.h"
#include "Synthesis/Neural/NeuralModel.h"
#include "Synthesis/World/WorldModelStore.h"

namespace lessampler {

    namespace {

        struct NeuralAnalysis final : Analysis {
            NeuralAnalysis(WorldModel world_model, std::shared_ptr<NeuralModel> neural_model, NeuralSource neural_source)
                : world(std::move(world_model)), vocoder(std::move(neural_model)), source(std::move(neural_source)) {}

            [[nodiscard]] VocoderKind kind() const noexcept override { return VocoderKind::neural; }

            WorldModel world;
            std::shared_ptr<NeuralModel> vocoder;
            NeuralSource source;
        };

        class NeuralBackend final : public VocoderBackend {
        public:
            [[nodiscard]] VocoderKind kind() const noexcept override { return VocoderKind::neural; }

            [[nodiscard]] std::string_view name() const noexcept override { return "neural"; }

            [[nodiscard]] std::uint32_t analysis_version() const noexcept override { return 3; }

            [[nodiscard]] AnalysisPtr Prepare(const AnalysisRequest &request) override {
                const auto configure = ResolveF0EstimatorConfig(request.configure, kind());
                if (configure.neural_model_path.empty()) {
                    throw parameter_error("The neural backend requires [neural] model_path");
                }
                auto vocoder = LoadNeuralModel(configure.neural_model_path, configure.neural_threads,
                                               configure.neural_spec);

                Timer timer;
                timer.SetTimer();
                auto world = LoadOrBuildWorldModel(request.source, configure, request.max_workers);
                LOG_EVAL << timer.GetTimer("Neural Model Prepare: ");
                LOG_INFO << std::format("Audio Sample Rate: {}", world.fs);
                LOG_INFO << std::format("Model Frame Period: {}", world.frame_period);
                LOG_INFO << std::format("Model FFT Size: {}", world.fft_size);

                timer.SetTimer();
                auto source = PrepareNeuralSource(request.source, configure);
                LOG_EVAL << timer.GetTimer("Neural Source Features: ");
                return std::make_shared<NeuralAnalysis>(std::move(world), std::move(vocoder), std::move(source));
            }

            [[nodiscard]] AudioBuffer Synthesize(const SynthesisRequest &request) override {
                const auto &analysis = static_cast<const NeuralAnalysis &>(request.analysis);
                const auto &spec = analysis.source.spec;
                const int sample_rate = analysis.world.fs;
                if (request.params.output_samples <= 0) {
                    throw parameter_error("The output sample count must be greater than zero");
                }
                const auto sample_count = static_cast<std::size_t>(request.params.output_samples);

                Timer timer;
                timer.SetTimer();
                const auto features = BuildNeuralFeatures(analysis.source, analysis.world, request.params);
                LOG_EVAL << timer.GetTimer("Neural Features: ");
                if (features.frames == 0 || features.mel.empty()) {
                    throw parameter_error("Neural vocoder produced no feature frames");
                }

                // Return exact zeros for a silent note instead of letting peak
                // normalization amplify model noise.
                if (*std::ranges::max_element(features.mel) < MelSilenceThreshold(spec)) {
                    return {std::vector<double>(sample_count, 0.0), sample_rate};
                }

                timer.SetTimer();
                const auto rendered = analysis.vocoder->Synthesize(features.mel, features.frames, features.f0,
                                                                   features.uv);
                LOG_EVAL << timer.GetTimer("Neural Synthesis: ");
                if (rendered.empty()) {
                    throw parameter_error("Neural vocoder returned an empty waveform");
                }

                std::vector<double> samples(rendered.begin(), rendered.end());
                if (sample_rate != spec.sample_rate) {
                    samples = Resample(samples, spec.sample_rate, sample_rate);
                }
                samples.resize(sample_count, 0.0);
                return {std::move(samples), sample_rate};
            }
        };

    }// namespace

    std::unique_ptr<VocoderBackend> CreateNeuralBackend() {
        return std::make_unique<NeuralBackend>();
    }

}// namespace lessampler
