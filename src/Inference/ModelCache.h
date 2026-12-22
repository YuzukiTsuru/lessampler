/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_INFERENCE_MODELCACHE_H
#define LESSAMPLER_INFERENCE_MODELCACHE_H

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace lessampler {

    /*
     * Identity of a loaded model: canonical path, file size and time, plus
     * the options it was loaded with.
     */
    [[nodiscard]] std::string ModelKey(const std::filesystem::path &path, int threads, std::string_view options);

    /*
     * Process-wide cache of loaded models. load runs under the lock, so
     * concurrent callers share one session.
     */
    template<typename Model>
    class ModelCache {
    public:
        template<typename Load>
        [[nodiscard]] std::shared_ptr<Model> Get(const std::string &key, Load &&load) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (const auto it = models_.find(key); it != models_.end()) {
                return it->second;
            }
            auto model = load();
            models_.emplace(key, model);
            return model;
        }

    private:
        std::mutex mutex_;
        std::unordered_map<std::string, std::shared_ptr<Model>> models_;
    };

}// namespace lessampler

#endif//LESSAMPLER_INFERENCE_MODELCACHE_H
