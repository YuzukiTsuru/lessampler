/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Core/Text.h"

#include <algorithm>
#include <cctype>

namespace lessampler {

    std::string_view Trim(std::string_view text) {
        const auto is_space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
        while (!text.empty() && is_space(text.front())) {
            text.remove_prefix(1);
        }
        while (!text.empty() && is_space(text.back())) {
            text.remove_suffix(1);
        }
        return text;
    }

    std::string ToLower(std::string_view text) {
        std::string lower(text);
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return lower;
    }

    std::string TomlQuote(std::string_view text) {
        std::string result;
        result.reserve(text.size() + 2);
        result.push_back('"');
        for (char c: text) {
            if (c == '\\' || c == '"') {
                result.push_back('\\');
            }
            result.push_back(c);
        }
        result.push_back('"');
        return result;
    }

}// namespace lessampler
