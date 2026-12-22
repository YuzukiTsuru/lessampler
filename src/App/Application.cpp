/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "App/Application.h"

#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

#include "App/Banner.h"
#include "App/CommandLine.h"
#include "App/Commands/Commands.h"
#include "Config/ConfigLoader.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Host/Wavtool/WavtoolProtocol.h"
#include "Synthesis/SongRenderer.h"

namespace lessampler {

    namespace {

        int run_wavtool(void (*command)(Arguments), Arguments args) {
            try {
                command(args);
                return 0;
            } catch (const std::exception &error) {
                std::cerr << error.what() << '\n';
                return 1;
            }
        }

        void require_song_renderer(std::string_view option) {
            if (!SongRendererAvailable()) {
                throw parameter_error(std::string(option) +
                                      " is unavailable: the neural backend is not enabled in this build");
            }
        }

    }// namespace

    int RunApplication(std::span<const std::string_view> args) {
        const Command command = ParseCommand(args);

        // These modes work without lessampler.less, so a broken
        // config cannot stop a UTAU host from concatenating.
        switch (command) {
            case Command::help:
                PrintLogo();
                PrintUsage();
                return 0;
            case Command::version:
                PrintLogo();
                return 0;
            case Command::usage:
                PrintUsage();
                return 0;
            case Command::wavtool_usage:
                WavtoolProtocol::PrintUsage(std::cerr);
                return 2;
            case Command::wavtool:
                return run_wavtool(AppendNote, args);
            case Command::wavtool_plan:
                return run_wavtool(RenderPlan, args);
            case Command::model_voicebank:
                PrintLogo();
                if (!std::filesystem::is_directory(args[1])) {
                    LOG_ERROR << "Modeling input is not a directory: " + std::string(args[1]);
                    PrintUsage();
                    return 0;
                }
                break;
            case Command::polish:
            case Command::feature_plan:
                require_song_renderer(args[1]);
                break;
            default:
                break;
        }

        const auto executable_dir = std::filesystem::weakly_canonical(std::filesystem::path(args[0])).parent_path();
        const Config configure = ConfigLoader(executable_dir).GetConfig();
        if (configure.debug_mode) {
            log::SetDebug(true);
        }

        switch (command) {
            case Command::model_voicebank:
                ModelVoicebank(args, configure);
                break;
            case Command::polish:
                PolishMix(args, configure);
                break;
            case Command::feature_plan:
                RenderFeaturePlan(args, configure);
                break;
            case Command::export_f0:
                ExportF0(args, configure);
                break;
            default:
                RenderNote(args, configure);
                break;
        }
        return 0;
    }

}// namespace lessampler
