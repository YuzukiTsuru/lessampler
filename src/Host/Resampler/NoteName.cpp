/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Host/Resampler/NoteName.h"

#include <cmath>
#include <format>

namespace lessampler {

    std::expected<double, std::string> NoteFrequency(std::string_view name) {
        if (name.size() < 2 || name.size() > 3) {
            return std::unexpected(std::format("expected a note name such as A4 or A#3, got '{}'", name));
        }

        const char note = name[0];
        int bias = 0;
        std::size_t octave_index = 1;
        if (name.size() == 3) {
            if (name[1] != '#') {
                return std::unexpected(std::format("unexpected accidental in '{}'", name));
            }
            bias = 1;
            octave_index = 2;
        }

        if (name[octave_index] < '0' || name[octave_index] > '9') {
            return std::unexpected(std::format("missing octave in '{}'", name));
        }

        int semitone = 0;
        switch (note) {
            case 'C':
                semitone = -9 + bias;
                break;
            case 'D':
                semitone = -7 + bias;
                break;
            case 'E':
                if (bias != 0) {
                    return std::unexpected(std::format("E# is not supported: '{}'", name));
                }
                semitone = -5;
                break;
            case 'F':
                semitone = -4 + bias;
                break;
            case 'G':
                semitone = -2 + bias;
                break;
            case 'A':
                semitone = bias;
                break;
            case 'B':
                if (bias != 0) {
                    return std::unexpected(std::format("B# is not supported: '{}'", name));
                }
                semitone = 2;
                break;
            default:
                return std::unexpected(std::format("unknown note '{}'", name));
        }

        const int octave = name[octave_index] - '0' - 4;
        return std::pow(2.0, octave) * std::pow(2.0, static_cast<double>(semitone) / 12.0) * 440.0;
    }

}// namespace lessampler
