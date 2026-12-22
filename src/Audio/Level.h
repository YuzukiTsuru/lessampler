/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_LEVEL_H
#define LESSAMPLER_AUDIO_LEVEL_H

#include <cstddef>
#include <span>

namespace lessampler {

    // Non-finite samples are ignored by all three measures.
    [[nodiscard]] double Peak(std::span<const double> samples);

    [[nodiscard]] double RootMeanSquare(std::span<const double> samples);

    /*
     * RMS of the samples above -40 dBFS, so pauses do not lower the level.
     * Falls back to the plain RMS when fewer than minimum_active qualify.
     */
    [[nodiscard]] double ActiveRms(std::span<const double> samples, std::size_t minimum_active = 1);

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_LEVEL_H
