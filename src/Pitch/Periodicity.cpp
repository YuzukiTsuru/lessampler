/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Pitch/Periodicity.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace lessampler {

    double PeriodSimilarity(std::span<const double> samples, std::size_t begin, std::size_t length,
                            std::size_t first_lag, std::size_t last_lag) {
        const auto stretch = samples.subspan(begin, length);
        const double power = std::inner_product(stretch.begin(), stretch.end(), stretch.begin(), 0.0);
        double best = 0.0;
        for (std::size_t lag = first_lag; lag <= last_lag; ++lag) {
            const auto later = samples.subspan(begin + lag, length);
            const double cross = std::inner_product(stretch.begin(), stretch.end(), later.begin(), 0.0);
            const double other = std::inner_product(later.begin(), later.end(), later.begin(), 0.0);
            if (power > 0.0 && other > 0.0) {
                best = std::max(best, cross / std::sqrt(power * other));
            }
        }
        return best;
    }

}// namespace lessampler
