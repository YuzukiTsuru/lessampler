/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Audio/PeakNormalizer.h"

#include <algorithm>
#include <cmath>

#include "Core/Log.h"

namespace lessampler {

    void NormalizePeak(std::span<double> samples, double volume) {
        double maximum = 0.0;
        for (double value: samples) {
            if (!std::isnan(value)) {
                maximum = std::max(maximum, std::abs(value));
            }
        }
        if (maximum == 0.0) {
            LOG_WARN << "Max AMP is Zero.";
            std::ranges::fill(samples, 0.0);
            return;
        }

        const double scale = 0.5 * volume / maximum;
        for (double &value: samples) {
            value = std::isnan(value) ? 0.0 : std::clamp(value * scale, -1.0, 1.0);
        }
    }

}// namespace lessampler
