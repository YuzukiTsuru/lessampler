/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_CORE_TEXT_H
#define LESSAMPLER_CORE_TEXT_H

#include <string>
#include <string_view>

namespace lessampler {

    [[nodiscard]] std::string_view Trim(std::string_view text);

    [[nodiscard]] std::string ToLower(std::string_view text);

    // A TOML basic string with backslashes and quotes escaped.
    [[nodiscard]] std::string TomlQuote(std::string_view text);

}// namespace lessampler

#endif//LESSAMPLER_CORE_TEXT_H
