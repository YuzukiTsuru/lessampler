/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Config/VoicebankConfig.h"

#include <format>
#include <utility>

#include <toml++/toml.hpp>

#include "Config/ConfigReader.h"
#include "Core/Constants.h"
#include "Core/Error.h"
#include "Core/Log.h"

namespace lessampler {

    namespace {

        std::filesystem::path directory_of(const std::filesystem::path &path) {
            if (std::filesystem::is_directory(path)) {
                return path;
            }
            const auto parent = path.parent_path();
            return parent.empty() ? std::filesystem::path(".") : parent;
        }

    }// namespace

    VoicebankConfig::VoicebankConfig(const std::filesystem::path &voice_file_path, Config configure)
        : config_(std::move(configure)), voice_dir_(directory_of(voice_file_path)) {
        SetVoiceConfig();
    }

    VoicebankConfig::VoicebankConfig(Config configure) : config_(std::move(configure)) {}

    void VoicebankConfig::SetVoiceConfig() {
        if (voice_dir_.empty()) {
            return;
        }

        config_path_ = voice_dir_ / std::string(lessampler::constants::voicebank_config_file_name);
        if (!std::filesystem::exists(config_path_)) {
            const auto legacy_path = voice_dir_ / std::string(lessampler::constants::legacy_voicebank_config_file_name);
            if (std::filesystem::exists(legacy_path)) {
                config_path_ = legacy_path;
            }
        }
        if (std::filesystem::exists(config_path_)) {
            parse_config();
        }
    }

    void VoicebankConfig::parse_config() {
        toml::table table;
        try {
            table = toml::parse_file(config_path_.string());
        } catch (const toml::parse_error &error) {
            throw parameter_error(std::format("Cannot parse voicebank config {}: {}",
                                              config_path_.string(), error.description()));
        }

        ApplyConfig(table, config_);
        ResolveModelPaths(config_, voice_dir_);
        LOG_DEBUG << std::format("Loaded voicebank config: {}", config_path_.string());
    }

    Config VoicebankConfig::GetConfig() const {
        return config_;
    }

}// namespace lessampler
