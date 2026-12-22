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

#include <filesystem>

#include "Core/Log.h"
#include "Engine/VoicebankModeler.h"

namespace lessampler {

    void ModelVoicebank(Arguments args, const Config &configure) {
        LOG_INFO << "Start modeling against the audio files in the provided destination folder...";
        VoicebankModeler modeler(std::filesystem::path(args[1]), configure);
        LOG_OK << "Modeling done.";
    }

}// namespace lessampler
