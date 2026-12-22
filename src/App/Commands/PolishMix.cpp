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

#include <string>

#include "Audio/Dsp/MasterChain.h"
#include "Audio/WavFile.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "Synthesis/SongRenderer.h"

namespace lessampler {

    void PolishMix(Arguments args, const Config &configure) {
        Timer timer;
        const AudioBuffer input = WavFile::ReadMono(args[2]);
        timer.SetTimer();
        auto result = PolishSong(input.samples, input.sample_rate, configure);
        LOG_INFO << timer.GetTimer("Neural polish: ");
        const std::string master = args.size() >= 5 ? std::string(args[4]) : configure.master_preset;
        MasterChain::Process(result.samples, result.sample_rate, 1, CreateMasterOptions(master));
        WavFile::WriteMono(args[3], result.samples, result.sample_rate);
        LOG_OK << "Polished " + std::string(args[2]) + " -> " + std::string(args[3]);
    }

}// namespace lessampler
