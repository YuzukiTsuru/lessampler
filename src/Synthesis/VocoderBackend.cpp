/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/VocoderBackend.h"

#include <utility>

#include "Core/Error.h"
#include "Synthesis/World/WorldBackend.h"

#if defined(LESSAMPLER_ENABLE_LLSM)
#include "Synthesis/Llsm/LlsmBackend.h"
#endif

#if defined(LESSAMPLER_ENABLE_NEURAL)
#include "Synthesis/Neural/FeatureAssembler.h"
#include "Synthesis/Neural/NeuralBackend.h"
#include "Synthesis/Neural/NeuralPolisher.h"
#endif

namespace lessampler {

    namespace backend {

        std::unique_ptr<VocoderBackend> CreateVocoderBackend(VocoderKind kind) {
            switch (kind) {
                case VocoderKind::world:
                    return CreateWorldBackend();
                case VocoderKind::llsm:
#if defined(LESSAMPLER_ENABLE_LLSM)
                    return CreateLlsmBackend();
#else
                    throw parameter_error("The LLSM backend is not enabled in this build");
#endif
                case VocoderKind::neural:
#if defined(LESSAMPLER_ENABLE_NEURAL)
                    return CreateNeuralBackend();
#else
                    throw parameter_error("The neural backend is not enabled in this build");
#endif
            }
            throw parameter_error("Unknown vocoder backend");
        }

        std::string AvailableVocoderBackends() {
            std::string backends = "world";
#if defined(LESSAMPLER_ENABLE_LLSM)
            backends += " llsm";
#endif
#if defined(LESSAMPLER_ENABLE_NEURAL)
            backends += " neural";
#endif
            return backends;
        }

        bool NeuralPolishAvailable() {
#if defined(LESSAMPLER_ENABLE_NEURAL)
            return true;
#else
            return false;
#endif
        }

        PolishResult PolishWaveform(std::span<const double> samples, int fs, const Config &configure) {
#if defined(LESSAMPLER_ENABLE_NEURAL)
            auto result = PolishWithNeural(samples, fs, configure);
            return {std::move(result.samples), result.sample_rate};
#else
            (void) samples;
            (void) fs;
            (void) configure;
            throw parameter_error("The neural backend is not enabled in this build");
#endif
        }

        bool NeuralFeatureAssemblyAvailable() {
#if defined(LESSAMPLER_ENABLE_NEURAL)
            return true;
#else
            return false;
#endif
        }

        FeatureAssembleResult AssembleFeatureTimeline(std::span<const FeatureSegment> segments, int sample_rate,
                                                      double peak_limit, const Config &configure) {
#if defined(LESSAMPLER_ENABLE_NEURAL)
            return lessampler::AssembleFeatureTimeline(segments, sample_rate, peak_limit, configure);
#else
            (void) segments;
            (void) sample_rate;
            (void) peak_limit;
            (void) configure;
            throw parameter_error("The neural backend is not enabled in this build");
#endif
        }

    }// namespace backend

}// namespace lessampler
