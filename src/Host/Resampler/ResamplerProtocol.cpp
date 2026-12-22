/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Host/Resampler/ResamplerProtocol.h"

#include <charconv>
#include <cmath>
#include <format>
#include <string>

#include "Core/Error.h"
#include "Host/Resampler/NoteName.h"

namespace lessampler {

    namespace {

        template<typename T>
        T parse_number(std::string_view text, std::string_view name) {
            T value{};
            const auto *begin = text.data();
            const auto *end = begin + text.size();
            const auto result = std::from_chars(begin, end, value);
            if (result.ec != std::errc{} || result.ptr != end) {
                throw parameter_error(std::format("Invalid {}: {}", name, text));
            }
            return value;
        }

    }// namespace

    ResamplerArguments ResamplerProtocol::Parse(std::span<const std::string_view> args) {
        if (args.size() < 4) {
            throw parameter_error("too few arguments for the UTAU resampler protocol");
        }

        ResamplerArguments result;
        result.input_file_name = std::string(args[1]);
        result.output_file_name = std::string(args[2]);

        if (args.size() > 4) {
            const auto time_percent = parse_number<int>(args[4], "time percent");
            result.velocity = std::pow(2.0, time_percent / 100.0 - 1.0);
        }
        if (args.size() > 5) {
            result.flags = std::string(args[5]);
        }
        if (args.size() > 6) {
            result.offset = parse_number<double>(args[6], "offset");
        }
        if (args.size() > 7) {
            result.required_length = parse_number<double>(args[7], "required length");
        }
        if (args.size() > 8) {
            result.fixed_length = parse_number<double>(args[8], "fixed length");
        }
        if (args.size() > 9) {
            result.cutoff = parse_number<double>(args[9], "last unused length");
        }
        if (args.size() > 10) {
            result.volume = parse_number<double>(args[10], "volume") * 0.01;
        }
        if (args.size() > 11) {
            result.modulation = parse_number<int>(args[11], "modulation");
        }
        if (args.size() > 12) {
            std::string_view tempo = args[12];
            if (tempo.starts_with('!')) {
                tempo.remove_prefix(1);
            }
            if (!tempo.empty()) {
                result.tempo = static_cast<int>(std::lround(parse_number<double>(tempo, "tempo")));
                if (result.tempo <= 0) {
                    throw parameter_error("Tempo must be greater than zero");
                }
            }
        }
        if (args.size() > 13) {
            result.has_pitch_bend = true;
            result.pitch_bend = std::string(args[13]);
        }

        const auto frequency = NoteFrequency(args[3]);
        if (!frequency) {
            throw parameter_error("Invalid note name '" + std::string(args[3]) + "': " + frequency.error());
        }
        result.target_f0 = *frequency;
        return result;
    }

}// namespace lessampler
