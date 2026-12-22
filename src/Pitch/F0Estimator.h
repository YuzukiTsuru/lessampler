/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_PITCH_F0ESTIMATOR_H
#define LESSAMPLER_PITCH_F0ESTIMATOR_H

#include <span>
#include <string_view>

#include "Pitch/F0Track.h"

namespace lessampler {

    class Config;

    /*
     * Backend-neutral F0 estimator. Implementations are created by the
     * factory in F0EstimatorFactory.h; WORLD, LLSM and neural backends never depend
     * on a concrete estimator type.
     */
    class F0Estimator {
    public:
        virtual ~F0Estimator() = default;

        [[nodiscard]] virtual std::string_view name() const noexcept = 0;

        [[nodiscard]] virtual F0Track Estimate(std::span<const double> x, int fs,
                                               const Config &configure) const = 0;
    };

}// namespace lessampler

#endif//LESSAMPLER_PITCH_F0ESTIMATOR_H
