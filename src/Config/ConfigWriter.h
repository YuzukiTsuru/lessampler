/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_CONFIG_CONFIGWRITER_H
#define LESSAMPLER_CONFIG_CONFIGWRITER_H

#include <filesystem>
#include <string>

#include "Config/Config.h"

namespace lessampler {

    // The complete lessampler.less text, including comments.
    [[nodiscard]] std::string FormatConfig(const Config &configure);

    void WriteConfig(const std::filesystem::path &path, const Config &configure);

}// namespace lessampler

#endif//LESSAMPLER_CONFIG_CONFIGWRITER_H
