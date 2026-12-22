/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Config/ConfigLoader.h"

#include <filesystem>
#include <format>
#include <system_error>

#include <toml++/toml.hpp>

#include "Config/ConfigReader.h"
#include "Config/ConfigWriter.h"
#include "Config/LegacyIni.h"
#include "Core/Constants.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "lessconfig.h"

namespace lessampler {

    ConfigLoader::ConfigLoader(const std::filesystem::path &exec_path) {
        SetConfig(exec_path);
    }

    ConfigLoader::~ConfigLoader() = default;

    void ConfigLoader::SetConfig(const std::filesystem::path &exec_path) {
        config_path_ = exec_path / std::string(lessampler::constants::config_file_name);
        const auto legacy_path = exec_path / std::string(lessampler::constants::legacy_config_file_name);

        if (!std::filesystem::exists(config_path_)) {
            if (std::filesystem::exists(legacy_path)) {
                migrate_legacy_config(legacy_path);
            } else {
                LOG_DEBUG << std::format("Config file not found, creating defaults: {}", config_path_.string());
                Config defaults;
                defaults.version = PROJECT_GIT_HASH;
                WriteConfig(config_path_, defaults);
            }
        }

        load_or_create();
    }

    void ConfigLoader::load_or_create() {
        toml::table table;
        try {
            table = toml::parse_file(config_path_.string());
        } catch (const toml::parse_error &error) {
            LOG_WARN << std::format("Cannot parse {} as TOML: {}. Trying the legacy INI format.",
                                    config_path_.string(), error.description());
            migrate_legacy_ini();
            try {
                table = toml::parse_file(config_path_.string());
            } catch (const toml::parse_error &second_error) {
                throw parameter_error(std::format("Cannot parse config file {}: {}",
                                                  config_path_.string(), second_error.description()));
            }
        }

        ApplyConfig(table, config_);
        ResolveModelPaths(config_, config_path_.parent_path());

        if (!config_.version.empty() && config_.version != PROJECT_GIT_HASH) {
            LOG_WARN << "Configure file version does not match software version.";
        }
    }

    void ConfigLoader::migrate_legacy_config(const std::filesystem::path &source_path) {
        Config migrated;

        try {
            const auto table = toml::parse_file(source_path.string());
            ApplyConfig(table, migrated);
        } catch (const toml::parse_error &) {
            migrated = Config{};
            if (!ReadLegacyIni(source_path, migrated)) {
                throw parameter_error(std::format("Cannot migrate legacy config file: {}", source_path.string()));
            }
        }

        migrated.version = PROJECT_GIT_HASH;
        WriteConfig(config_path_, migrated);

        const auto backup = source_path.string() + ".bak";
        std::error_code error;
        std::filesystem::copy_file(source_path, backup,
                                   std::filesystem::copy_options::overwrite_existing, error);
        if (error) {
            LOG_WARN << std::format("Cannot back up legacy config {}: {}", source_path.string(), error.message());
        }

        LOG_WARN << std::format("Migrated {} to {}", source_path.string(), config_path_.string());
    }

    void ConfigLoader::migrate_legacy_ini() {
        Config migrated;
        migrated.version = PROJECT_GIT_HASH;

        if (!ReadLegacyIni(config_path_, migrated)) {
            throw parameter_error(std::format("Cannot migrate legacy config file: {}", config_path_.string()));
        }

        const std::filesystem::path backup = config_path_.string() + ".bak";
        std::error_code error;
        std::filesystem::copy_file(config_path_, backup,
                                   std::filesystem::copy_options::overwrite_existing, error);
        if (error) {
            throw file_open_error(backup.string());
        }

        WriteConfig(config_path_, migrated);
        LOG_WARN << std::format("Migrated legacy INI config to TOML: {}", config_path_.string());
    }

    Config ConfigLoader::GetConfig() const {
        return config_;
    }

}// namespace lessampler
