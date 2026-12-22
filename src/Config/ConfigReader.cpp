/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Config/ConfigReader.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Core/Error.h"
#include "Core/Log.h"
#include "Core/MasterPresetKind.h"
#include "Core/Text.h"

namespace lessampler {

    namespace {

        [[noreturn]] void invalid_value(std::string_view section, std::string_view key, std::string_view reason) {
            throw parameter_error(std::format("{}.{}: {}", section, key, reason));
        }

        double read_double(const toml::table &table, std::string_view section, std::string_view key, double current) {
            const auto node = table[key];
            if (!node) {
                return current;
            }
            if (auto value = node.value<double>()) {
                return *value;
            }
            if (auto value = node.value<std::int64_t>()) {
                return static_cast<double>(*value);
            }
            invalid_value(section, key, "expected a number");
        }

        std::int64_t read_int(const toml::table &table, std::string_view section, std::string_view key, std::int64_t current) {
            const auto node = table[key];
            if (!node) {
                return current;
            }
            if (auto value = node.value<std::int64_t>()) {
                return *value;
            }
            if (auto value = node.value<double>()) {
                const auto rounded = static_cast<std::int64_t>(*value);
                if (static_cast<double>(rounded) == *value) {
                    return rounded;
                }
                invalid_value(section, key, "expected an integer");
            }
            invalid_value(section, key, "expected a number");
        }

        std::string read_string(const toml::table &table, std::string_view section, std::string_view key,
                                std::string current) {
            const auto node = table[key];
            if (!node) {
                return current;
            }
            if (auto value = node.value<std::string>()) {
                return *value;
            }
            invalid_value(section, key, "expected a string");
        }

        bool read_bool(const toml::table &table, std::string_view section, std::string_view key, bool current) {
            const auto node = table[key];
            if (!node) {
                return current;
            }
            if (auto value = node.value<bool>()) {
                return *value;
            }
            invalid_value(section, key, "expected a boolean");
        }

        void require_positive(double value, std::string_view section, std::string_view key) {
            if (!(value > 0.0)) {
                invalid_value(section, key, "must be greater than zero");
            }
        }

    }// namespace

    void ApplyConfig(const toml::table &table, Config &configure) {
        if (const auto *section = table["config"].as_table()) {
            if (const auto value = (*section)["version"].value<std::string>()) {
                configure.version = *value;
            }
            if (const auto value = (*section)["debug"].value<bool>()) {
                configure.debug_mode = *value;
            }
        }

        if (const auto *section = table["audio_model"].as_table()) {
            if (const auto value = (*section)["backend"].value<std::string>()) {
                const auto backend = ParseVocoderKind(*value);
                if (!backend) {
                    invalid_value("audio_model", "backend", "expected \"world\", \"llsm\", or \"neural\"");
                }
                configure.vocoder = *backend;
            }
            configure.audio_model_frame_period = read_double(*section, "audio_model", "frame_period",
                                                             configure.audio_model_frame_period);
            configure.model_amp = read_double(*section, "audio_model", "model_amp", configure.model_amp);

            const auto fft_node = (*section)["fft_size"];
            if (const auto value = fft_node.value<std::string>()) {
                if (*value == "auto") {
                    configure.custom_fft_size = false;
                    configure.fft_size = 0;
                } else {
                    invalid_value("audio_model", "fft_size", "expected \"auto\" or an integer");
                }
            } else if (fft_node) {
                const auto int_value = read_int(*section, "audio_model", "fft_size", configure.fft_size);
                if (int_value <= 0) {
                    invalid_value("audio_model", "fft_size", "must be greater than zero");
                }
                configure.custom_fft_size = true;
                configure.fft_size = static_cast<int>(int_value);
            }
        }

        if (const auto *section = table["f0"].as_table()) {
            if (const auto value = (*section)["estimator"].value<std::string>()) {
                const auto kind = ParseF0EstimatorKind(*value);
                if (!kind) {
                    invalid_value("f0", "estimator",
                                  "expected \"auto\", \"harvest\", \"dio\", \"llsm\", or \"neural\"");
                }
                configure.f0_estimator = *kind;
                if ((*section)["f0_mode"]) {
                    LOG_WARN << "[f0] f0_mode is deprecated and ignored because [f0] estimator is set";
                }
            } else if (const auto mode = (*section)["f0_mode"].value<std::string>()) {
                const auto kind = ParseF0EstimatorKind(*mode);
                if (!kind || (*kind != F0EstimatorKind::harvest && *kind != F0EstimatorKind::dio)) {
                    invalid_value("f0", "f0_mode", "expected \"DIO\" or \"HARVEST\"");
                }
                configure.f0_estimator = *kind;
                LOG_WARN << "[f0] f0_mode is deprecated; use [f0] estimator";
            }
            configure.f0_speed = static_cast<int>(read_int(*section, "f0", "f0_speed", configure.f0_speed));
            configure.f0_dio_floor = read_double(*section, "f0", "f0_dio_floor", configure.f0_dio_floor);
            configure.f0_harvest_floor = read_double(*section, "f0", "f0_harvest_floor", configure.f0_harvest_floor);
            configure.f0_ceil = read_double(*section, "f0", "f0_ceil", configure.f0_ceil);
            configure.f0_cheap_trick_floor = read_double(*section, "f0", "f0_cheap_trick_floor",
                                                         configure.f0_cheap_trick_floor);
            configure.f0_allow_range = read_double(*section, "f0", "f0_allow_range", configure.f0_allow_range);
            configure.f0_neural_model_path = read_string(*section, "f0", "neural_model_path",
                                                         configure.f0_neural_model_path);
            configure.f0_neural_threads = static_cast<int>(
                    read_int(*section, "f0", "neural_threads", configure.f0_neural_threads));
            configure.f0_neural_threshold = read_double(*section, "f0", "neural_threshold",
                                                        configure.f0_neural_threshold);
            configure.f0_neural_floor = read_double(*section, "f0", "neural_floor", configure.f0_neural_floor);
            configure.f0_neural_ceil = read_double(*section, "f0", "neural_ceil", configure.f0_neural_ceil);
        }

        if (const auto *section = table["ap"].as_table()) {
            configure.ap_threshold = read_double(*section, "ap", "ap_threshold", configure.ap_threshold);
        }

        if (const auto *section = table["neural"].as_table()) {
            if (const auto preset = (*section)["preset"].value<std::string>()) {
                if (preset->empty()) {
                    configure.neural_spec = CreateNeuralVocoderPreset(NeuralVocoderPresetKind::nhv);
                } else {
                    const auto kind = ParseNeuralVocoderPresetKind(*preset);
                    if (!kind) {
                        invalid_value("neural", "preset", "expected \"nhv\" or \"pc-nsf-hifigan\"");
                    }
                    configure.neural_spec = CreateNeuralVocoderPreset(*kind);
                }
            }
            auto &spec = configure.neural_spec;
            if (const auto value = (*section)["frontend"].value<std::string>()) {
                const auto kind = ParseNeuralFrontendKind(*value);
                if (!kind) {
                    invalid_value("neural", "frontend", "expected \"world\", \"world-spectral\", \"source-mel\", or \"source-wave\"");
                }
                configure.neural_frontend = *kind;
            }
            configure.neural_source_hop = static_cast<int>(
                    read_int(*section, "neural", "source_hop", configure.neural_source_hop));
            if (const auto value = (*section)["model_path"].value<std::string>()) {
                configure.neural_model_path = *value;
            }
            configure.neural_threads = static_cast<int>(read_int(*section, "neural", "threads", configure.neural_threads));
            configure.neural_target_rms = read_double(*section, "neural", "target_rms", configure.neural_target_rms);

            spec.sample_rate = static_cast<int>(read_int(*section, "neural", "sample_rate", spec.sample_rate));
            spec.hop_size = static_cast<int>(read_int(*section, "neural", "hop_size", spec.hop_size));
            spec.fft_size = static_cast<int>(read_int(*section, "neural", "fft_size", spec.fft_size));
            spec.mel_bins = static_cast<int>(read_int(*section, "neural", "mel_bins", spec.mel_bins));
            spec.mel_fmin = read_double(*section, "neural", "mel_fmin", spec.mel_fmin);
            spec.mel_fmax = read_double(*section, "neural", "mel_fmax", spec.mel_fmax);
            spec.f0_min = read_double(*section, "neural", "f0_min", spec.f0_min);
            spec.f0_max = read_double(*section, "neural", "f0_max", spec.f0_max);
            spec.has_f0 = read_bool(*section, "neural", "has_f0", spec.has_f0);
            spec.has_uv = read_bool(*section, "neural", "has_uv", spec.has_uv);
            spec.pitch_controllable = read_bool(*section, "neural", "pitch_controllable", spec.pitch_controllable);
            spec.normalize_mel = read_bool(*section, "neural", "normalize_mel", spec.normalize_mel);
            spec.mel_input = read_string(*section, "neural", "mel_input", spec.mel_input);
            spec.f0_input = read_string(*section, "neural", "f0_input", spec.f0_input);
            spec.uv_input = read_string(*section, "neural", "uv_input", spec.uv_input);
            spec.waveform_output = read_string(*section, "neural", "waveform_output", spec.waveform_output);
            try {
                spec.mel_base = NeuralVocoderSpec::parse_mel_base(
                        read_string(*section, "neural", "mel_base", std::string(NeuralVocoderSpec::mel_base_name(spec.mel_base))));
                spec.mel_scale = NeuralVocoderSpec::parse_mel_scale(
                        read_string(*section, "neural", "mel_scale", std::string(NeuralVocoderSpec::mel_scale_name(spec.mel_scale))));
                spec.mel_layout = NeuralVocoderSpec::parse_mel_layout(
                        read_string(*section, "neural", "mel_layout", std::string(NeuralVocoderSpec::mel_layout_name(spec.mel_layout))));
            } catch (const std::invalid_argument &error) {
                invalid_value("neural", "mel_base/mel_scale/mel_layout", error.what());
            }
            const auto error = spec.Validate();
            if (!error.empty()) {
                invalid_value("neural", "config", error);
            }
        }

        if (const auto *section = table["master"].as_table()) {
            if (const auto value = (*section)["preset"].value<std::string>()) {
                const auto kind = ParseMasterPresetKind(*value);
                if (!kind) {
                    invalid_value("master", "preset", "expected \"none\", \"natural\", \"warm\", or \"power\"");
                }
                configure.master_preset = std::string(MasterPresetKindName(*kind));
            }
        }

        if (const auto *section = table["style"].as_table()) {
            if (const auto value = (*section)["default"].value<std::string>()) {
                const auto kind = ParseVoiceStyleKind(*value);
                if (!kind) {
                    invalid_value("style", "default", "expected \"natural\", \"clear\", \"cry\", or \"growl\"");
                }
                configure.style_default = *kind;
            }
            configure.style_amount = read_double(*section, "style", "amount", configure.style_amount);
            configure.style_morph_ms = read_double(*section, "style", "morph_ms", configure.style_morph_ms);
        }

        require_positive(configure.audio_model_frame_period, "audio_model", "frame_period");
        if (configure.model_amp < 0.0) {
            invalid_value("audio_model", "model_amp", "must be zero or greater");
        }
        if (configure.custom_fft_size && configure.fft_size <= 0) {
            invalid_value("audio_model", "fft_size", "must be greater than zero");
        }
        if (configure.f0_speed <= 0) {
            invalid_value("f0", "f0_speed", "must be greater than zero");
        }
        require_positive(configure.f0_dio_floor, "f0", "f0_dio_floor");
        require_positive(configure.f0_harvest_floor, "f0", "f0_harvest_floor");
        require_positive(configure.f0_ceil, "f0", "f0_ceil");
        require_positive(configure.f0_cheap_trick_floor, "f0", "f0_cheap_trick_floor");
        if (configure.f0_allow_range < 0.0) {
            invalid_value("f0", "f0_allow_range", "must be zero or greater");
        }
        if (configure.f0_neural_threads < 0) {
            invalid_value("f0", "neural_threads", "must be zero or greater");
        }
        if (configure.f0_neural_threshold < 0.0 || configure.f0_neural_threshold > 1.0) {
            invalid_value("f0", "neural_threshold", "must be between 0 and 1");
        }
        require_positive(configure.f0_neural_floor, "f0", "neural_floor");
        require_positive(configure.f0_neural_ceil, "f0", "neural_ceil");
        if (configure.f0_neural_ceil <= configure.f0_neural_floor) {
            invalid_value("f0", "neural_ceil", "must be greater than neural_floor");
        }
        if (configure.ap_threshold < 0.0 || configure.ap_threshold > 1.0) {
            invalid_value("ap", "ap_threshold", "must be between 0 and 1");
        }
        if (configure.neural_threads < 0) {
            invalid_value("neural", "threads", "must be zero or greater");
        }
        if (configure.neural_source_hop <= 0) {
            invalid_value("neural", "source_hop", "must be greater than zero");
        }
        if (configure.neural_source_hop > configure.neural_spec.fft_size) {
            invalid_value("neural", "source_hop", "must not exceed fft_size");
        }
        require_positive(configure.neural_target_rms, "neural", "target_rms");
        if (configure.style_amount < 0.0 || configure.style_amount > 1.0) {
            invalid_value("style", "amount", "must be between 0 and 1");
        }
        if (configure.style_morph_ms < 0.0) {
            invalid_value("style", "morph_ms", "must be zero or greater");
        }
    }

    void ResolveModelPaths(Config &configure, const std::filesystem::path &base) {
        const auto resolve = [&](std::string &path) {
            if (path.empty()) {
                return;
            }
            const std::filesystem::path model_path(path);
            if (model_path.is_relative()) {
                path = (base / model_path).lexically_normal().string();
            }
        };
        resolve(configure.neural_model_path);
        resolve(configure.f0_neural_model_path);
    }

}// namespace lessampler
