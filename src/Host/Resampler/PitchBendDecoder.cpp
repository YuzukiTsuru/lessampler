/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Host/Resampler/PitchBendDecoder.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <string_view>

namespace lessampler {

    namespace {

        int decode_digit(char value) {
            if (value >= '0' && value <= '9') {
                return value - '0' + 52;
            }
            if (value >= 'A' && value <= 'Z') {
                return value - 'A';
            }
            if (value >= 'a' && value <= 'z') {
                return value - 'a' + 26;
            }
            if (value == '+') {
                return 62;
            }
            if (value == '/') {
                return 63;
            }
            return 0;
        }

    }// namespace

    std::vector<int> DecodePitchBend(std::string_view text, int count) {
        std::vector<int> values(static_cast<std::size_t>(std::max(0, count)), 0);
        std::size_t index = 0;
        std::size_t cursor = 0;
        int last_value = 0;

        while (index < text.size()) {
            if (text[index] == '#') {
                const auto end = text.find('#', index + 1);
                if (end == std::string_view::npos) {
                    break;
                }

                int repeat = 0;
                const auto digits = text.substr(index + 1, end - index - 1);
                const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), repeat);
                if (result.ec == std::errc{} && result.ptr == digits.data() + digits.size() && repeat > 0) {
                    const auto available = values.size() - std::min(values.size(), cursor);
                    const auto count_to_write = std::min(static_cast<std::size_t>(repeat), available);
                    std::fill_n(values.begin() + static_cast<std::ptrdiff_t>(cursor), count_to_write, last_value);
                    cursor += count_to_write;
                }
                index = end + 1;
                continue;
            }

            if (index + 1 >= text.size()) {
                break;
            }

            int value = decode_digit(text[index]) * 64 + decode_digit(text[index + 1]);
            if (value > 2047) {
                value -= 4096;
            }
            last_value = value;
            if (cursor < values.size()) {
                values[cursor++] = value;
            }
            index += 2;
        }
        return values;
    }

}// namespace lessampler
