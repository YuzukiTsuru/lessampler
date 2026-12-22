/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Audio/Level.h"

#include <algorithm>
#include <cmath>

namespace lessampler {

    double Peak(std::span<const double> samples) {
        double peak = 0.0;
        for (double value: samples) {
            if (std::isfinite(value)) {
                peak = std::max(peak, std::abs(value));
            }
        }
        return peak;
    }

    double RootMeanSquare(std::span<const double> samples) {
        if (samples.empty()) {
            return 0.0;
        }
        double sum = 0.0;
        for (double value: samples) {
            if (std::isfinite(value)) {
                sum += value * value;
            }
        }
        return std::sqrt(sum / static_cast<double>(samples.size()));
    }

    double ActiveRms(std::span<const double> samples, std::size_t minimum_active) {
        constexpr double threshold = 0.01;// -40 dBFS
        double sum = 0.0;
        std::size_t active = 0;
        for (double value: samples) {
            if (std::isfinite(value) && std::abs(value) > threshold) {
                sum += value * value;
                ++active;
            }
        }
        if (active < std::max<std::size_t>(1, minimum_active)) {
            return RootMeanSquare(samples);
        }
        return std::sqrt(sum / static_cast<double>(active));
    }

}// namespace lessampler
