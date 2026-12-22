/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_PITCH_PERIODICITY_H
#define LESSAMPLER_PITCH_PERIODICITY_H

#include <cstddef>
#include <span>

namespace lessampler {

    /*
     * How well a stretch of a waveform repeats after the best lag in a range:
     * the normalized correlation, at least 0 and up to 1. The caller keeps
     * begin + length + last_lag inside the samples.
     */
    [[nodiscard]] double PeriodSimilarity(std::span<const double> samples, std::size_t begin, std::size_t length,
                                          std::size_t first_lag, std::size_t last_lag);

}// namespace lessampler

#endif//LESSAMPLER_PITCH_PERIODICITY_H
