/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_WORLD_WORLDTRANSFORM_H
#define LESSAMPLER_SYNTHESIS_WORLD_WORLDTRANSFORM_H

#include "Synthesis/NoteParams.h"
#include "Synthesis/World/WorldModel.h"

namespace lessampler {

    /*
     * Re-target an analysis to one note: UTAU time map, pitch, and the clear
     * and cry voice colors. The result has params.required_frame frames.
     */
    [[nodiscard]] WorldModel TransformWorld(const WorldModel &source, const NoteParams &params);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_WORLD_WORLDTRANSFORM_H
