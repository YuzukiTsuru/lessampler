/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Config/LegacyIni.h"

#include <charconv>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include "Core/Text.h"

namespace lessampler {

    namespace {

        template<typename T>
        bool parse_number(std::string_view text, T &value) {
            const auto *begin = text.data();
            const auto *end = begin + text.size();
            const auto result = std::from_chars(begin, end, value);
            return result.ec == std::errc{} && result.ptr == end;
        }

        bool parse_bool(std::string_view text, bool &value) {
            if (text == "1" || text == "true" || text == "TRUE" || text == "True") {
                value = true;
                return true;
            }
            if (text == "0" || text == "false" || text == "FALSE" || text == "False") {
                value = false;
                return true;
            }
            return false;
        }

    }// namespace

    bool ReadLegacyIni(const std::filesystem::path &path, Config &configure) {
        std::ifstream in(path);
        if (!in) {
            return false;
        }

        std::string line;
        std::string section;
        while (std::getline(in, line)) {
            std::string_view value(line);
            if (!value.empty() && value.back() == '\r') {
                value.remove_suffix(1);
            }
            value = Trim(value);
            if (value.empty() || value.front() == '#' || value.front() == ';') {
                continue;
            }

            if (value.front() == '[' && value.back() == ']') {
                section = std::string(Trim(value.substr(1, value.size() - 2)));
                continue;
            }

            const auto separator = value.find('=');
            if (separator == std::string_view::npos) {
                continue;
            }

            const auto key = Trim(value.substr(0, separator));
            auto raw_value = Trim(value.substr(separator + 1));
            const auto comment = raw_value.find_first_of("#;");
            if (comment != std::string_view::npos) {
                raw_value = Trim(raw_value.substr(0, comment));
            }

            if (section == "config") {
                if (key == "version") {
                    configure.version = std::string(raw_value);
                } else if (key == "debug") {
                    if (!parse_bool(raw_value, configure.debug_mode)) {
                        return false;
                    }
                }
            } else if (section == "audio_model") {
                if (key == "backend") {
                    const auto backend = ParseVocoderKind(raw_value);
                    if (!backend) {
                        return false;
                    }
                    configure.vocoder = *backend;
                } else if (key == "frame_period") {
                    if (!parse_number(raw_value, configure.audio_model_frame_period)) {
                        return false;
                    }
                } else if (key == "fft_size") {
                    if (raw_value == "auto") {
                        configure.custom_fft_size = false;
                        configure.fft_size = 0;
                    } else {
                        if (!parse_number(raw_value, configure.fft_size)) {
                            return false;
                        }
                        configure.custom_fft_size = true;
                    }
                } else if (key == "model_amp") {
                    if (!parse_number(raw_value, configure.model_amp)) {
                        return false;
                    }
                }
            } else if (section == "f0") {
                if (key == "estimator") {
                    const auto kind = ParseF0EstimatorKind(raw_value);
                    if (!kind) {
                        return false;
                    }
                    configure.f0_estimator = *kind;
                } else if (key == "f0_mode") {
                    const auto kind = ParseF0EstimatorKind(raw_value);
                    if (!kind || (*kind != F0EstimatorKind::harvest && *kind != F0EstimatorKind::dio)) {
                        return false;
                    }
                    configure.f0_estimator = *kind;
                } else if (key == "f0_speed") {
                    if (!parse_number(raw_value, configure.f0_speed)) {
                        return false;
                    }
                } else if (key == "f0_dio_floor") {
                    if (!parse_number(raw_value, configure.f0_dio_floor)) {
                        return false;
                    }
                } else if (key == "f0_harvest_floor") {
                    if (!parse_number(raw_value, configure.f0_harvest_floor)) {
                        return false;
                    }
                } else if (key == "f0_ceil") {
                    if (!parse_number(raw_value, configure.f0_ceil)) {
                        return false;
                    }
                } else if (key == "f0_cheap_trick_floor") {
                    if (!parse_number(raw_value, configure.f0_cheap_trick_floor)) {
                        return false;
                    }
                } else if (key == "f0_allow_range") {
                    if (!parse_number(raw_value, configure.f0_allow_range)) {
                        return false;
                    }
                }
            } else if (section == "ap") {
                if (key == "ap_threshold") {
                    if (!parse_number(raw_value, configure.ap_threshold)) {
                        return false;
                    }
                }
            }
        }

        return true;
    }

}// namespace lessampler
