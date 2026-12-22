/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_WORLD_WORLDMODEL_H
#define LESSAMPLER_SYNTHESIS_WORLD_WORLDMODEL_H

#include <cstddef>
#include <vector>

#include "Core/Matrix.h"

namespace lessampler {

    struct WorldModel {
        double frame_period = 0.0;
        int fs = 0;
        int w_length = 0;
        int fft_size = 0;
        std::size_t x_length = 0;

        std::vector<double> f0;
        Matrix spectrogram;
        Matrix aperiodicity;
    };

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_WORLD_WORLDMODEL_H
