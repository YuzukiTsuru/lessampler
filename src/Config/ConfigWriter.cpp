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

#include "Core/Error.h"
#include "Core/Text.h"

namespace lessampler {

    std::string FormatConfig(const Config &configure) {
        const std::string fft_size = configure.custom_fft_size ? std::to_string(configure.fft_size) : "\"auto\"";
        return std::format(R"(# lessampler configuration
# Changing audio_model, f0, or ap settings invalidates existing .lessaudio caches.

[config]
version = {}
debug = {}

[audio_model]
backend = "{}"           # "world", "llsm", or "neural"
frame_period = {}
fft_size = {}        # "auto" or an integer such as 1024
model_amp = {}           # 0 disables AutoAMP before modeling

[f0]
estimator = "{}"         # "auto", "harvest", "dio", "llsm", or "neural"
f0_speed = {}
f0_dio_floor = {}
f0_harvest_floor = {}
f0_ceil = {}
f0_cheap_trick_floor = {}
f0_allow_range = {}
neural_model_path = {}   # RMVPE ONNX model; independent of [neural] model_path
neural_threads = {}
neural_threshold = {}
neural_floor = {}
neural_ceil = {}

[ap]
ap_threshold = {}

[neural]
# NHVSing-compatible ONNX model used by backend = "neural".
frontend = {}          # "world", "world-spectral", "source-mel", or "source-wave"
source_hop = {}        # mel hop used by the source-mel frontend
preset = {}            # "nhv" or "pc-nsf-hifigan"
model_path = {}
threads = {}           # 0 lets ONNX Runtime choose
target_rms = {}        # feature normalization used during training
sample_rate = {}
hop_size = {}
fft_size = {}
mel_bins = {}
mel_fmin = {}
mel_fmax = {}
mel_base = {}          # "e" or "10"
mel_scale = {}         # "slaney" or "htk"
mel_layout = {}        # "time-major" or "bin-major"
has_f0 = {}
has_uv = {}
pitch_controllable = {}
normalize_mel = {}
f0_min = {}
f0_max = {}
mel_input = {}
f0_input = {}
uv_input = {}
waveform_output = {}

[master]
preset = {}            # none / natural / warm / power

[style]
default = {}            # natural / clear / cry / growl
amount = {}
morph_ms = {}
)",
                           TomlQuote(configure.version),
                           configure.debug_mode,
                           VocoderKindName(configure.vocoder),
                           configure.audio_model_frame_period,
                           fft_size,
                           configure.model_amp,
                           F0EstimatorKindName(configure.f0_estimator),
                           configure.f0_speed,
                           configure.f0_dio_floor,
                           configure.f0_harvest_floor,
                           configure.f0_ceil,
                           configure.f0_cheap_trick_floor,
                           configure.f0_allow_range,
                           TomlQuote(configure.f0_neural_model_path),
                           configure.f0_neural_threads,
                           configure.f0_neural_threshold,
                           configure.f0_neural_floor,
                           configure.f0_neural_ceil,
                           configure.ap_threshold,
                           TomlQuote(NeuralFrontendKindName(configure.neural_frontend)),
                           configure.neural_source_hop,
                           TomlQuote(configure.neural_spec.preset),
                           TomlQuote(configure.neural_model_path),
                           configure.neural_threads,
                           configure.neural_target_rms,
                           configure.neural_spec.sample_rate,
                           configure.neural_spec.hop_size,
                           configure.neural_spec.fft_size,
                           configure.neural_spec.mel_bins,
                           configure.neural_spec.mel_fmin,
                           configure.neural_spec.mel_fmax,
                           TomlQuote(NeuralVocoderSpec::mel_base_name(configure.neural_spec.mel_base)),
                           TomlQuote(NeuralVocoderSpec::mel_scale_name(configure.neural_spec.mel_scale)),
                           TomlQuote(NeuralVocoderSpec::mel_layout_name(configure.neural_spec.mel_layout)),
                           configure.neural_spec.has_f0,
                           configure.neural_spec.has_uv,
                           configure.neural_spec.pitch_controllable,
                           configure.neural_spec.normalize_mel,
                           configure.neural_spec.f0_min,
                           configure.neural_spec.f0_max,
                           TomlQuote(configure.neural_spec.mel_input),
                           TomlQuote(configure.neural_spec.f0_input),
                           TomlQuote(configure.neural_spec.uv_input),
                           TomlQuote(configure.neural_spec.waveform_output),
                           TomlQuote(configure.master_preset),
                           TomlQuote(VoiceStyleKindName(configure.style_default)),
                           configure.style_amount,
                           configure.style_morph_ms);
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
