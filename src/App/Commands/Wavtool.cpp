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

#include <filesystem>

#include "Assembly/Mixer.h"
#include "Audio/WavFile.h"
#include "Host/Wavtool/WavtoolPlan.h"
#include "Host/Wavtool/WavtoolProtocol.h"

namespace lessampler {

    void AppendNote(Arguments args) {
        const auto request = WavtoolProtocol::Parse(args);

        int sample_rate = 44100;
        int channels = 1;
        if (std::filesystem::exists(request.input)) {
            const auto info = WavFile::Probe(request.input);
            sample_rate = info.sample_rate;
            channels = info.channels;
        }

        auto output = Mixer::LoadOrCreate(request.output, sample_rate, channels);
        Mixer::AppendRelative(output,
                              MixSegment{request.input, request.skip_ms, request.length_ms, request.envelope},
                              request.overlap_ms);
        Mixer::Write(output, request.output);
    }

    void RenderPlan(Arguments args) {
        const auto plan = WavtoolPlan::Parse(std::filesystem::path(args[2]));
        WavtoolPlan::Run(plan);
    }

}// namespace lessampler
