/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "App/Commands/Commands.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

#include "Audio/WavFile.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Pitch/F0EstimatorFactory.h"

namespace lessampler {

    void ExportF0(Arguments args, const Config &configure) {
        const AudioBuffer input = WavFile::ReadMono(args[2]);
        const auto resolved = ResolveF0EstimatorConfig(configure, configure.vocoder);
        auto estimator = CreateF0Estimator(resolved.f0_estimator, resolved);
        const auto track = estimator->Estimate(input.samples, input.sample_rate, resolved);
        const std::filesystem::path output(args[3]);
        if (!output.parent_path().empty()) {
            std::filesystem::create_directories(output.parent_path());
        }
        std::ofstream stream(output);
        if (!stream) {
            throw file_open_error(output.string());
        }
        stream << "time_ms,f0_hz\n";
        const auto count = std::min(track.time_axis.size(), track.f0.size());
        for (std::size_t i = 0; i < count; ++i) {
            stream << track.time_axis[i] * 1000.0 << ',' << track.f0[i] << '\n';
        }
        if (!stream) {
            throw file_open_error(output.string());
        }
        LOG_OK << "F0 written to " + output.string();
    }

}// namespace lessampler
