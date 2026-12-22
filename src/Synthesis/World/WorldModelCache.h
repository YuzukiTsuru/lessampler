/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_WORLD_WORLDMODELCACHE_H
#define LESSAMPLER_SYNTHESIS_WORLD_WORLDMODELCACHE_H

#include <filesystem>

#include "Config/Config.h"
#include "Synthesis/World/WorldModel.h"

namespace lessampler {

    // The .lessaudio file beside a sample.
    [[nodiscard]] std::filesystem::path WorldCachePath(const std::filesystem::path &sample_path);

    /*
     * True when the cache exists and matches the configuration and the
     * sample. Only the header is read.
     */
    [[nodiscard]] bool WorldCacheIsCurrent(const std::filesystem::path &sample_path, const Config &configure);

    // Throws when the cache is missing, stale, or malformed.
    [[nodiscard]] WorldModel LoadWorldCache(const std::filesystem::path &sample_path, const Config &configure);

    void SaveWorldCache(const std::filesystem::path &sample_path, const WorldModel &model, const Config &configure);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_WORLD_WORLDMODELCACHE_H
