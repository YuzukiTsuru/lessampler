/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_CONFIG_CONFIGREADER_H
#define LESSAMPLER_CONFIG_CONFIGREADER_H

#include <filesystem>

#include <toml++/toml.hpp>

#include "Config/Config.h"

namespace lessampler {

    /*
     * Apply a parsed TOML table to an existing configuration. Missing keys
     * keep their current value; invalid values raise parameter_error.
     */
    void ApplyConfig(const toml::table &table, Config &configure);

    /*
     * Resolve neural vocoder and F0 model paths relative to the config file or
     * voicebank directory that defined them.
     */
    void ResolveModelPaths(Config &configure, const std::filesystem::path &base);

}// namespace lessampler

#endif//LESSAMPLER_CONFIG_CONFIGREADER_H
