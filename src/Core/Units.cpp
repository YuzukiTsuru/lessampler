/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Core/Units.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Core/Error.h"

namespace lessampler {

    std::int64_t MillisecondsToSamples(double milliseconds, int sample_rate) {
        if (!std::isfinite(milliseconds)) {
            throw parameter_error("A duration must be finite");
        }
        const double samples = std::round(std::max(0.0, milliseconds) * static_cast<double>(sample_rate) / 1000.0);
        constexpr double max_samples = static_cast<double>(std::numeric_limits<std::int64_t>::max() / 2);
        return static_cast<std::int64_t>(std::min(samples, max_samples));
    }

}// namespace lessampler
