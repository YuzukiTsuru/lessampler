/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_RESAMPLE_H
#define LESSAMPLER_AUDIO_RESAMPLE_H

#include <span>
#include <vector>

namespace lessampler {

    /*
     * Windowed-sinc resampler with a low-pass cutoff below the smaller
     * Nyquist frequency. Shared by the neural front end and RMVPE.
     */
    [[nodiscard]] std::vector<double> Resample(std::span<const double> samples, int from_rate, int to_rate);

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_RESAMPLE_H
