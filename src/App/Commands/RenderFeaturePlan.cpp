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

#include "Assembly/PhraseDynamics.h"
#include "Audio/Dsp/MasterChain.h"
#include "Audio/WavFile.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "Host/Wavtool/WavtoolPlan.h"
#include "Synthesis/SongRenderer.h"

namespace lessampler {

    void RenderFeaturePlan(Arguments args, const Config &configure) {
        const auto plan = WavtoolPlan::Parse(args[2]);
        if (!plan.output.parent_path().empty()) {
            std::filesystem::create_directories(plan.output.parent_path());
        }
        Timer timer;
        const int sample_rate = plan.sample_rate > 0 ? plan.sample_rate : 44100;
        auto result = RenderTimeline(plan.notes, sample_rate, plan.peak_normalize, plan.smooth_joins, configure);
        LOG_INFO << timer.GetTimer("Feature assembly: ");
        PhraseDynamics::Process(result.samples, result.sample_rate, 1, plan.notes, plan.dynamics);
        MasterChain::Process(result.samples, result.sample_rate, 1, CreateMasterOptions(plan.master));
        WavFile::WriteMono(plan.output, result.samples, result.sample_rate);
        LOG_OK << "Feature assembly written to " + plan.output.string();
    }

}// namespace lessampler
