/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_WORLD_BREATHYVOICE_H
#define LESSAMPLER_SYNTHESIS_WORLD_BREATHYVOICE_H

#include <span>

#include "Synthesis/World/WorldModel.h"

namespace lessampler {

    /*
     * Give breathy frames their air back. D4C measures aperiodicity from 3 kHz
     * up and calls everything below almost pure voice, so a voice fading into
     * breath hums. Measure the band from 1 to 3 kHz in the waveform and raise
     * the aperiodicity there. Frames that repeat well are not touched.
     */
    void RestoreBreathyVoice(std::span<const double> samples, WorldModel &model);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_WORLD_BREATHYVOICE_H
