/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/World/WorldModelStore.h"

#include <span>
#include <string>
#include <vector>

#include "Audio/Dsp/NoiseReducer.h"
#include "Audio/PeakNormalizer.h"
#include "Core/Log.h"
#include "Pitch/F0EstimatorFactory.h"
#include "Synthesis/World/WorldAnalyzer.h"
#include "Synthesis/World/WorldModelCache.h"

namespace lessampler {

    WorldModel LoadOrBuildWorldModel(const SampleSource &source, const Config &configure, int max_workers) {
        const auto resolved = ResolveF0EstimatorConfig(configure, configure.vocoder);
        if (WorldCacheIsCurrent(source.path(), resolved)) {
            try {
                return LoadWorldCache(source.path(), resolved);
            } catch (const std::exception &error) {
                LOG_WARN << "Cannot read WORLD model cache, rebuilding: " + std::string(error.what());
            }
        }

        auto samples = ReduceNoise(source.samples(), source.info().sample_rate);
        if (resolved.model_amp != 0.0) {
            NormalizePeak(samples, resolved.model_amp);
        }

        auto model = AnalyzeWorld(samples, source.info().sample_rate, resolved, max_workers);
        try {
            SaveWorldCache(source.path(), model, resolved);
        } catch (const std::exception &error) {
            LOG_WARN << "Cannot save WORLD model cache: " + std::string(error.what());
        }
        return model;
    }

}// namespace lessampler
