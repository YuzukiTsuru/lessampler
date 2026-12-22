/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "App/Banner.h"

#include <array>
#include <cstddef>
#include <format>
#include <iostream>
#include <string>
#include <string_view>

#include "Core/Log.h"
#include "Pitch/F0EstimatorFactory.h"
#include "Synthesis/VocoderBackend.h"
#include "lessconfig.h"

namespace lessampler {

    namespace {

        std::string compiler_label() {
#if defined(__clang__)
            return std::format("Clang {}", __clang_version__);
#elif defined(__GNUC__)
            return std::format("GCC {}.{}.{}", __GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
            return std::format("MSVC {}", _MSC_VER);
#else
            return "unknown compiler";
#endif
        }

        std::string architecture_label() {
#if defined(__x86_64__) || defined(_M_X64)
            return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
            return "aarch64";
#elif defined(__i386__) || defined(_M_IX86)
            return "x86";
#elif defined(__arm__) || defined(_M_ARM)
            return "arm";
#else
            return "unknown";
#endif
        }

        std::string platform_label() {
#if defined(_WIN32)
            return "windows";
#elif defined(__APPLE__)
            return "macos";
#elif defined(__linux__)
            return "linux";
#else
            return "unknown";
#endif
        }

    }// namespace

    void PrintLogo() {
        using namespace lessampler::log;
        enable_ansi();

        static constexpr std::array<std::string_view, 4> logo{
                " _                           _         ",
                "| |___ ___ ___ ___ _____ ___| |___ ___ ",
                "| | -_|_ -|_ -| .'|     | . | | -_|  _|",
                "|_|___|___|___|__,|_|_|_|  _|_|___|_|  ",
        };
        constexpr std::size_t rule_width = 39;
        const std::string rule(rule_width, '*');

        std::cout << '\n';
        for (std::string_view line: logo) {
            std::cout << color::cyan << line << color::reset << '\n';
        }
        std::cout << color::bright_cyan << rule << color::reset << '\n'
                  << color::bold << std::format(" lessampler v{} Commit: {}", PROJECT_VER, PROJECT_GIT_HASH)
                  << color::reset << '\n'
                  << color::dim << " github.com/YuzukiTsuru/lessampler" << color::reset << '\n'
                  << color::bright_cyan << rule << color::reset << '\n'
                  << color::dim << std::format(" Built by: {} ({})", compiler_label(), std::format("{} {}", platform_label(), architecture_label()))
                  << color::reset << '\n'
                  << color::dim << std::format(" Backends: {}", AvailableVocoderBackends())
                  << color::reset << '\n'
                  << color::dim << std::format(" F0 estimators: {}", AvailableF0Estimators())
                  << color::reset << '\n'
                  << color::dim << " Copyright (c) 2018 - 2026 YuzukiTsuru" << color::reset << '\n'
                  << std::endl;
    }

    void PrintUsage() {
        std::cout << "Usage:\n"
                     "  lessampler --help | --version\n"
                     "  lessampler <voicebank-directory>\n"
                     "  lessampler --polish <in.wav> <out.wav> [none|natural|warm|power]\n"
                     "  lessampler --feature-plan <plan.toml>\n"
                     "  lessampler --f0 <in.wav> <out.csv>\n"
                     "  lessampler <in.wav> <out.wav> <note> [time%] [flags] [offset] [required]\n"
                     "             [fixed] [blank] [volume] [modulation] [tempo] [pitchbend]\n"
                     "  lessampler --plan <plan.toml>\n"
                     "  lessampler <out.wav> <in.wav> <skip_ms> <length_ms> <p1> <p2> <p3> <v1>\n"
                     "             <v2> <v3> <v4> <overlap> <p4> <p5> <v5>\n"
                     "\n"
                     "The last form is the classic UTAU wavtool protocol; it is selected by\n"
                     "passing exactly 15 positional arguments.\n"
                  << std::endl;
    }

}// namespace lessampler
