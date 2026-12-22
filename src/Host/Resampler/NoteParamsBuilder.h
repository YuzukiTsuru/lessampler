/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_HOST_RESAMPLER_NOTEPARAMSBUILDER_H
#define LESSAMPLER_HOST_RESAMPLER_NOTEPARAMSBUILDER_H

#include "Audio/AudioInfo.h"
#include "Host/Resampler/ResamplerArguments.h"
#include "Synthesis/NoteParams.h"

namespace lessampler {

    /*
     * Fit the UTAU arguments to a sample and derive the render parameters.
     * Throws parameter_error when the sample cannot satisfy the request.
     */
    [[nodiscard]] NoteParams BuildNoteParams(const ResamplerArguments &arguments, const AudioInfo &audio);

}// namespace lessampler

#endif//LESSAMPLER_HOST_RESAMPLER_NOTEPARAMSBUILDER_H
