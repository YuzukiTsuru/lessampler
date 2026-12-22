/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_HOST_RESAMPLER_NOTENAME_H
#define LESSAMPLER_HOST_RESAMPLER_NOTENAME_H

#include <expected>
#include <string>
#include <string_view>

namespace lessampler {

    /*
     * Equal-tempered frequency of a UTAU note name such as A4 or C#5, with
     * A4 = 440 Hz. The error describes why the name is invalid.
     */
    [[nodiscard]] std::expected<double, std::string> NoteFrequency(std::string_view name);

}// namespace lessampler

#endif//LESSAMPLER_HOST_RESAMPLER_NOTENAME_H
