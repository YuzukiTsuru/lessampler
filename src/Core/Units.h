/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_CORE_UNITS_H
#define LESSAMPLER_CORE_UNITS_H

#include <cstdint>

namespace lessampler {

    /*
     * Rounded sample count for a duration. Negative durations are zero; a
     * non-finite duration throws parameter_error.
     */
    [[nodiscard]] std::int64_t MillisecondsToSamples(double milliseconds, int sample_rate);

}// namespace lessampler

#endif//LESSAMPLER_CORE_UNITS_H
