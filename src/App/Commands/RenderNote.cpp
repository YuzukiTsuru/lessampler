/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "App/Commands/Commands.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "Audio/SampleSource.h"
#include "Audio/WavFile.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "Engine/RenderEngine.h"
#include "Host/Resampler/NoteParamsBuilder.h"
#include "Host/Resampler/ResamplerProtocol.h"
#include "lessconfig.h"

namespace lessampler {

    namespace {

        constexpr int kSilenceSampleRate = 44100;

        void render_silence(Arguments args) {
            LOG_WARN << "No Audio File input. Generate Blank Audio";
            const auto params = ResamplerProtocol::Parse(args);
            const auto sample_count = static_cast<std::size_t>(params.required_length * 0.001 * kSilenceSampleRate) + 1;
            const std::vector<double> blank(sample_count, 0.0);
            WavFile::WriteMono(params.output_file_name, blank, kSilenceSampleRate);
        }

    }// namespace

    void RenderNote(Arguments args, const Config &configure) {
        LOG_INFO << "lessampler Copyright (c) 2018 - 2026, YuzukiTsuru, Version: " + std::string(PROJECT_GIT_HASH);
        LOG_INFO << "Audio File: " + std::string(args[1]);

        Timer timer;

        if (!std::filesystem::exists(args[1])) {
            // UTAU uses missing files such as x.wav for rests.
            render_silence(args);
            LOG_OK << "All Process Done: " + timer.EndTimer();
            return;
        }

        const std::filesystem::path input_path(args[1]);
        const SampleSource source(input_path);

        RenderEngine engine(configure);
        const auto effective = engine.configs().Resolve(input_path);
        const auto params = BuildNoteParams(ResamplerProtocol::Parse(args),
                                            source.audio_info(effective.audio_model_frame_period));

        timer.SetTimer();
        auto result = engine.Render(source, params);
        LOG_INFO << timer.GetTimer("Render: ");

        timer.SetTimer();
        WavFile::WriteMono(params.output_file_name, result.samples, result.sample_rate);
        LOG_EVAL << timer.GetTimer("Write WAV: ");

        LOG_OK << "All Process Done: " + timer.EndTimer();
    }

}// namespace lessampler
