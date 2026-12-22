/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "NeuralBackend.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "Core/Exception.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "MelSpectrogram.h"
#include "NeuralFeatures.h"
#include "NeuralModel.h"
#include "Vocoder/Common/F0Estimator.h"
#include "Vocoder/World/WorldModelStore.h"
#include "Vocoder/World/WorldSynthesizer.h"
#include "Vocoder/World/WorldTransform.h"

namespace lessampler {

    namespace backend {

        namespace {

            class NeuralAnalysis final : public Analysis {
            public:
                NeuralAnalysis(WorldModel model, std::shared_ptr<NeuralModel> neural, double target_rms,
                               NeuralVocoderSpec spec)
                    : model_(std::move(model)), neural_(std::move(neural)), target_rms_(target_rms),
                      spec_(std::move(spec)) {}

                [[nodiscard]] VocoderKind kind() const noexcept override { return VocoderKind::neural; }

                [[nodiscard]] const WorldModel &model() const noexcept { return model_; }

                [[nodiscard]] const std::shared_ptr<NeuralModel> &neural() const noexcept { return neural_; }

                [[nodiscard]] double target_rms() const noexcept { return target_rms_; }

                [[nodiscard]] const NeuralVocoderSpec &spec() const noexcept { return spec_; }

            private:
                WorldModel model_;
                std::shared_ptr<NeuralModel> neural_;
                double target_rms_ = 0.111;
                NeuralVocoderSpec spec_;
            };

            /*
             * WORLD stores an always-positive F0 after the UTAU transform, so
             * voicing comes from the low-band aperiodicity instead. Unvoiced
             * frames become zero, the F0Track convention.
             */
            F0Track voiced_track(const WorldModel &model) {
                F0Track track;
                track.frame_period = model.frame_period;
                track.f0 = model.f0;

                const auto &aperiodicity = model.aperiodicity;
                if (aperiodicity.rows() == 0 || aperiodicity.cols() == 0 || model.fs <= 0 || model.fft_size <= 0) {
                    return track;
                }
                const auto bins = std::clamp<std::size_t>(
                        static_cast<std::size_t>(4000.0 * static_cast<double>(model.fft_size) /
                                                 static_cast<double>(model.fs)),
                        1, aperiodicity.cols());
                for (std::size_t i = 0; i < track.f0.size(); ++i) {
                    const auto row = std::min(i, aperiodicity.rows() - 1);
                    double sum = 0.0;
                    for (std::size_t bin = 0; bin < bins; ++bin) {
                        sum += aperiodicity[row][bin];
                    }
                    if (sum / static_cast<double>(bins) > 0.5) {
                        track.f0[i] = 0.0;
                    }
                }
                return track;
            }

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

                    auto neural = LoadNeuralModel(configure.neural_model_path,
                                                  configure.neural_threads,
                                                  configure.neural_spec);

                    Timer timer;
                    timer.SetTimer();
                    auto model = LoadOrBuildWorldModel(request.source, configure, request.max_workers);
                    LOG_EVAL << timer.GetTimer("Neural Model Prepare: ");

                    LOG_INFO << std::format("Audio Sample Rate: {}", model.fs);
                    LOG_INFO << std::format("Model Frame Period: {}", model.frame_period);
                    LOG_INFO << std::format("Model FFT Size: {}", model.fft_size);

                    return std::make_shared<NeuralAnalysis>(std::move(model), std::move(neural),
                                                            configure.neural_target_rms,
                                                            configure.neural_spec);
                }

                [[nodiscard]] RenderResult Synthesize(const SynthesisRequest &request) override {
                    const auto &analysis = static_cast<const NeuralAnalysis &>(request.analysis);
                    const auto &spec = analysis.spec();
                    if (request.params.output_samples <= 0) {
                        throw parameter_error("The output sample count must be greater than zero");
                    }

                    Timer timer;
                    timer.SetTimer();
                    WorldTransform transform(analysis.model(), request.params);
                    const auto &transformed = transform.GetTransAudioModel();
                    LOG_EVAL << timer.GetTimer("Neural WORLD Transform: ");

                    // WORLD provides the time/pitch-transformed spectral
                    // envelope. Rendering it also gives the neural front end a
                    // waveform with the exact feature statistics it expects.
                    timer.SetTimer();
                    const auto world_audio = SynthesizeWorld(transformed, request.params.output_samples);
                    LOG_EVAL << timer.GetTimer("Neural WORLD Synthesis: ");

                    timer.SetTimer();
                    const MelSpectrogram extractor(spec);
                    const auto model_rate_audio = PadToHop(
                            MelSpectrogram::Resample(world_audio, transformed.fs, spec.sample_rate), spec.hop_size);
                    const auto mel = extractor.Extract(model_rate_audio, spec.sample_rate, analysis.target_rms());
                    const auto frames = mel.size() / static_cast<std::size_t>(spec.mel_bins);
                    LOG_EVAL << timer.GetTimer("Neural Mel Extraction: ");

                    if (frames == 0) {
                        throw parameter_error("Neural vocoder produced no feature frames");
                    }

                    // NHVSing's preprocessing treats a segment whose loudest
                    // mel bin stays below -9.2 as silence. Return exact zeros
                    // instead of letting AutoAMP amplify model noise.
                    if (*std::ranges::max_element(mel) < MelSilenceThreshold(spec)) {
                        return {std::vector<double>(static_cast<std::size_t>(request.params.output_samples), 0.0),
                                transformed.fs};
                    }

                    std::vector<float> f0;
                    std::vector<float> uv;
                    BuildMelF0Track(voiced_track(transformed), frames, f0, uv, spec);

                    timer.SetTimer();
                    const auto neural_audio = analysis.neural()->Synthesize(mel, frames, f0, uv);
                    LOG_EVAL << timer.GetTimer("Neural Synthesis: ");

                    if (neural_audio.empty()) {
                        throw parameter_error("Neural vocoder returned an empty waveform");
                    }

                    timer.SetTimer();
                    std::vector<double> samples;
                    if (transformed.fs == spec.sample_rate) {
                        samples.assign(neural_audio.begin(), neural_audio.end());
                    } else {
                        const std::vector<double> input(neural_audio.begin(), neural_audio.end());
                        samples = MelSpectrogram::Resample(input, spec.sample_rate, transformed.fs);
                    }

                    const auto target_samples = static_cast<std::size_t>(request.params.output_samples);
                    if (samples.size() > target_samples) {
                        samples.resize(target_samples);
                    } else if (samples.size() < target_samples) {
                        samples.resize(target_samples, 0.0);
                    }
                    LOG_EVAL << timer.GetTimer("Neural Resample: ");

                    return {std::move(samples), transformed.fs};
                }
            };

        }// namespace

        std::unique_ptr<VocoderBackend> CreateNeuralBackend() {
            return std::make_unique<NeuralBackend>();
        }

    }// namespace backend

}// namespace lessampler
