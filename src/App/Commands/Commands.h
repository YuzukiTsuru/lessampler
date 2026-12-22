/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_APP_COMMANDS_COMMANDS_H
#define LESSAMPLER_APP_COMMANDS_COMMANDS_H

#include <span>
#include <string_view>

#include "Config/Config.h"

namespace lessampler {

    // One function per mode. args is the whole command line.
    using Arguments = std::span<const std::string_view>;

    // UTAU resampler: one note. A missing input file renders silence.
    void RenderNote(Arguments args, const Config &configure);

    // Analyze every sample in a voicebank folder.
    void ModelVoicebank(Arguments args, const Config &configure);

    // Whole-song neural resynthesis of a finished mix.
    void PolishMix(Arguments args, const Config &configure);

    // Feature-level assembly of a plan with one vocoder pass.
    void RenderFeaturePlan(Arguments args, const Config &configure);

    void ExportF0(Arguments args, const Config &configure);

    // Classic 15-argument UTAU wavtool: append one note to the output.
    void AppendNote(Arguments args);

    // Wavtool batch mode.
    void RenderPlan(Arguments args);

}// namespace lessampler

#endif//LESSAMPLER_APP_COMMANDS_COMMANDS_H
