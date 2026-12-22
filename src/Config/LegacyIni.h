/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_CONFIG_LEGACYINI_H
#define LESSAMPLER_CONFIG_LEGACYINI_H

#include <filesystem>

#include "Config/Config.h"

namespace lessampler {

    /*
     * Read the pre-TOML lessampler.fex format. Returns false when the file
     * cannot be read or contains a value that cannot be converted.
     */
    [[nodiscard]] bool ReadLegacyIni(const std::filesystem::path &path, Config &configure);

}// namespace lessampler

#endif//LESSAMPLER_CONFIG_LEGACYINI_H
