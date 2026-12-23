/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_ASSEMBLY_TIMELINE_H
#define LESSAMPLER_ASSEMBLY_TIMELINE_H

#include <filesystem>
#include <optional>

#include "Assembly/Envelope.h"

namespace lessampler {

    /*
     * One rendered note on the song timeline. length_ms of input, starting at
     * skip_ms, is placed at position_ms and shaped by the envelope. A missing
     * input file is silence.
     */
    struct TimelineNote {
        std::filesystem::path input;
        double position_ms = 0.0;
        double skip_ms = 0.0;
        double length_ms = 0.0;
        Envelope envelope;
        // Sung directly after the previous note in the list, without a rest.
        bool connected = false;
        // MIDI number of a sung note; a breath has none.
        std::optional<double> pitch;
    };

}// namespace lessampler

#endif//LESSAMPLER_ASSEMBLY_TIMELINE_H
