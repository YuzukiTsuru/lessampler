/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_NOTEPARAMS_H
#define LESSAMPLER_SYNTHESIS_NOTEPARAMS_H

#include <string>
#include <vector>

#include "Core/VoiceStyle.h"

namespace lessampler {

    /*
     * Everything a backend needs to render one note. Times are milliseconds;
     * BuildNoteParams() derives them from the host's arguments.
     */
    struct NoteParams {
        std::string output_file_name;

        // Time map: the fixed part plays at velocity, the rest is stretched.
        double offset = 0.0;
        double velocity = 0.0;
        double required_length = 0.0;
        double fixed_length = 0.0;
        double base_length = 0.0;
        double stretch_ratio = 0.0;
        int output_samples = 0;
        int required_frame = 0;

        // Pitch: target frequency, bend in cents every pitch_step samples, and
        // how much of the source contour to keep in percent.
        double target_f0 = 0.0;
        std::vector<int> pitch_bend;
        int pitch_step = 256;
        int modulation = 0;

        double volume = 1.0;

        // Synthesis-only voice color. Not part of the analysis cache key.
        VoiceStyle style;
    };

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_NOTEPARAMS_H
