/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Inference/ModelCache.h"

#include <system_error>

namespace lessampler {

    std::string ModelKey(const std::filesystem::path &path, int threads, std::string_view options) {
        std::error_code error;
        const auto canonical = std::filesystem::weakly_canonical(path, error);
        std::string key = error ? path.lexically_normal().string() : canonical.string();
        key += "|" + std::to_string(threads) + "|" + std::string(options);

        const auto size = std::filesystem::file_size(path, error);
        if (!error) {
            key += "|" + std::to_string(size);
        }
        const auto mtime = std::filesystem::last_write_time(path, error);
        if (!error) {
            key += "|" + std::to_string(mtime.time_since_epoch().count());
        }
        return key;
    }

}// namespace lessampler
