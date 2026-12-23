/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_HOST_WAVTOOL_WAVTOOLPLAN_H
#define LESSAMPLER_HOST_WAVTOOL_WAVTOOLPLAN_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "Assembly/Timeline.h"

namespace lessampler {

    struct WavtoolPlan {
        std::filesystem::path output;
        int sample_rate = 0;
        int channels = 0;
        double peak_normalize = 0.0;
        std::string master = "none";
        // join = "smooth": crossfade, align and level-match connected notes.
        bool smooth_joins = false;
        // Amount of phrase dynamics, 0 to 1. Needs the pitch of the notes.
        double dynamics = 0.0;
        std::vector<TimelineNote> notes;

        [[nodiscard]] static WavtoolPlan Parse(const std::filesystem::path &path);
        static void Run(const WavtoolPlan &plan);
    };

}// namespace lessampler

#endif//LESSAMPLER_HOST_WAVTOOL_WAVTOOLPLAN_H
