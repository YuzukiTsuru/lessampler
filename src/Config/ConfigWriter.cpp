/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Config/ConfigWriter.h"

#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <type_traits>

#include "Core/Error.h"
#include "Core/Text.h"

namespace lessampler {

    namespace {

        // The settings of one section that differ from their defaults.
        class ChangedKeys {
        public:
            template<typename T>
            void Add(std::string_view key, const T &value, const T &fallback) {
                if (value == fallback) {
                    return;
                }
                if constexpr (std::is_same_v<T, std::string>) {
                    text_ += std::format("{} = {}\n", key, TomlQuote(value));
                } else {
                    text_ += std::format("{} = {}\n", key, value);
                }
            }

            // Values stored as an enum, by name.
            void AddName(std::string_view key, std::string_view value, std::string_view fallback) {
                Add(key, std::string(value), std::string(fallback));
            }

            [[nodiscard]] const std::string &text() const { return text_; }

        private:
            std::string text_;
        };

    }// namespace

    std::string FormatConfig(const Config &configure) {
        const Config defaults;

        ChangedKeys model;
        model.Add("frame_period", configure.audio_model_frame_period, defaults.audio_model_frame_period);
        if (configure.custom_fft_size) {
            model.Add("fft_size", configure.fft_size, 0);
        }
        model.Add("model_amp", configure.model_amp, defaults.model_amp);

        ChangedKeys f0;
        f0.AddName("estimator", F0EstimatorKindName(configure.f0_estimator), F0EstimatorKindName(defaults.f0_estimator));
        f0.Add("f0_speed", configure.f0_speed, defaults.f0_speed);
        f0.Add("f0_dio_floor", configure.f0_dio_floor, defaults.f0_dio_floor);
        f0.Add("f0_harvest_floor", configure.f0_harvest_floor, defaults.f0_harvest_floor);
        f0.Add("f0_ceil", configure.f0_ceil, defaults.f0_ceil);
        f0.Add("f0_cheap_trick_floor", configure.f0_cheap_trick_floor, defaults.f0_cheap_trick_floor);
        f0.Add("f0_allow_range", configure.f0_allow_range, defaults.f0_allow_range);
        f0.Add("neural_threads", configure.f0_neural_threads, defaults.f0_neural_threads);
        f0.Add("neural_threshold", configure.f0_neural_threshold, defaults.f0_neural_threshold);
        f0.Add("neural_floor", configure.f0_neural_floor, defaults.f0_neural_floor);
        f0.Add("neural_ceil", configure.f0_neural_ceil, defaults.f0_neural_ceil);

        ChangedKeys ap;
        ap.Add("ap_threshold", configure.ap_threshold, defaults.ap_threshold);

        // The preset already describes the model; write only what it does not.
        const auto &spec = configure.neural_spec;
        const auto preset_kind = ParseNeuralVocoderPresetKind(spec.preset);
        const auto preset = CreateNeuralVocoderPreset(preset_kind.value_or(NeuralVocoderPresetKind::nhv));
        ChangedKeys neural;
        neural.AddName("frontend", NeuralFrontendKindName(configure.neural_frontend),
                       NeuralFrontendKindName(defaults.neural_frontend));
        neural.Add("source_hop", configure.neural_source_hop, defaults.neural_source_hop);
        neural.Add("threads", configure.neural_threads, defaults.neural_threads);
        neural.Add("target_rms", configure.neural_target_rms, defaults.neural_target_rms);
        neural.Add("sample_rate", spec.sample_rate, preset.sample_rate);
        neural.Add("hop_size", spec.hop_size, preset.hop_size);
        neural.Add("fft_size", spec.fft_size, preset.fft_size);
        neural.Add("mel_bins", spec.mel_bins, preset.mel_bins);
        neural.Add("mel_fmin", spec.mel_fmin, preset.mel_fmin);
        neural.Add("mel_fmax", spec.mel_fmax, preset.mel_fmax);
        neural.AddName("mel_base", NeuralVocoderSpec::mel_base_name(spec.mel_base),
                       NeuralVocoderSpec::mel_base_name(preset.mel_base));
        neural.AddName("mel_scale", NeuralVocoderSpec::mel_scale_name(spec.mel_scale),
                       NeuralVocoderSpec::mel_scale_name(preset.mel_scale));
        neural.AddName("mel_layout", NeuralVocoderSpec::mel_layout_name(spec.mel_layout),
                       NeuralVocoderSpec::mel_layout_name(preset.mel_layout));
        neural.Add("has_f0", spec.has_f0, preset.has_f0);
        neural.Add("has_uv", spec.has_uv, preset.has_uv);
        neural.Add("pitch_controllable", spec.pitch_controllable, preset.pitch_controllable);
        neural.Add("normalize_mel", spec.normalize_mel, preset.normalize_mel);
        neural.Add("f0_min", spec.f0_min, preset.f0_min);
        neural.Add("f0_max", spec.f0_max, preset.f0_max);
        neural.Add("mel_input", spec.mel_input, preset.mel_input);
        neural.Add("f0_input", spec.f0_input, preset.f0_input);
        neural.Add("uv_input", spec.uv_input, preset.uv_input);
        neural.Add("waveform_output", spec.waveform_output, preset.waveform_output);

        ChangedKeys style;
        style.Add("amount", configure.style_amount, defaults.style_amount);
        style.Add("morph_ms", configure.style_morph_ms, defaults.style_morph_ms);

        std::string text = std::format(R"(# lessampler configuration
# These are the settings worth choosing; everything else is automatic.
# The advanced keys are listed in the documentation and still work here.

[config]
version = {}
debug = {}

[audio_model]
backend = "{}"  # "world", "llsm", or "neural"
{}
[f0]
neural_model_path = {}  # optional RMVPE pitch model
{}
[neural]
preset = {}  # "nhv" or "pc-nsf-hifigan"
model_path = {}  # vocoder model for backend = "neural" and --polish
{}
[master]
preset = {}  # "none", "natural", "warm", or "power"

[style]
default = {}  # "natural", "clear", "cry", or "growl"
{})",
                                       TomlQuote(configure.version), configure.debug_mode,
                                       VocoderKindName(configure.vocoder), model.text(),
                                       TomlQuote(configure.f0_neural_model_path), f0.text(), TomlQuote(spec.preset),
                                       TomlQuote(configure.neural_model_path), neural.text(),
                                       TomlQuote(configure.master_preset),
                                       TomlQuote(VoiceStyleKindName(configure.style_default)), style.text());
        if (!ap.text().empty()) {
            text += "\n[ap]\n" + ap.text();
        }
        return text;
    }

    void WriteConfig(const std::filesystem::path &path, const Config &configure) {
        std::ofstream out(path);
        if (!out) {
            throw file_open_error(path.string());
        }
        out << FormatConfig(configure);
        if (!out) {
            throw file_open_error(path.string());
        }
    }

}// namespace lessampler
