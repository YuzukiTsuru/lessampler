/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_PEAKNORMALIZER_H
#define LESSAMPLER_AUDIO_PEAKNORMALIZER_H

#include <span>

namespace lessampler {

    /*
     * Scale the loudest sample to 0.5 * volume in place, clamp to [-1, 1] and
     * replace NaN with zero. Silence stays silent.
     */
    void NormalizePeak(std::span<double> samples, double volume);

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_PEAKNORMALIZER_H
