/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_APP_COMMANDLINE_H
#define LESSAMPLER_APP_COMMANDLINE_H

#include <span>
#include <string_view>

namespace lessampler {

    enum class Command {
        // Logo and usage; also the result of an incomplete command line.
        help,
        version,
        // A named mode with the wrong number of arguments: usage only.
        usage,
        wavtool_usage,
        wavtool,
        wavtool_plan,
        model_voicebank,
        render_note,
        polish,
        feature_plan,
        export_f0,
    };

    /*
     * Select the mode for a command line. args includes the program name.
     * This only looks at the arguments; it does not print or touch files.
     */
    [[nodiscard]] Command ParseCommand(std::span<const std::string_view> args);

}// namespace lessampler

#endif//LESSAMPLER_APP_COMMANDLINE_H
