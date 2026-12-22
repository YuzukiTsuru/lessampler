/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "App/CommandLine.h"

#include <cstddef>

namespace lessampler {

    Command ParseCommand(std::span<const std::string_view> args) {
        const std::size_t count = args.size();
        if (count < 2) {
            return Command::help;
        }

        const std::string_view first = args[1];
        if (first == "--help" || first == "-h") {
            return Command::help;
        }
        if (first == "--version" || first == "-V") {
            return Command::version;
        }
        if (first == "--plan") {
            return count == 3 ? Command::wavtool_plan : Command::wavtool_usage;
        }
        // The classic UTAU wavtool protocol always passes 15 positional
        // arguments and a resampler call at most 13, so the count decides.
        if (count == 16 && !first.starts_with("--")) {
            return Command::wavtool;
        }
        if (first == "--polish") {
            return count == 4 || count == 5 ? Command::polish : Command::usage;
        }
        if (first == "--f0") {
            return count == 4 ? Command::export_f0 : Command::usage;
        }
        if (first == "--feature-plan") {
            return count == 3 ? Command::feature_plan : Command::usage;
        }
        if (count == 2) {
            return Command::model_voicebank;
        }
        if (count == 3) {
            return Command::help;
        }
        return Command::render_note;
    }

}// namespace lessampler
