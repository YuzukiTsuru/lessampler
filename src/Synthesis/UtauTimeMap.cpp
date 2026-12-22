/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/UtauTimeMap.h"

#include <algorithm>
#include <cmath>

namespace lessampler {

    double SourceTimeMs(const NoteParams &params, double output_ms) {
        if (output_ms < params.base_length) {
            return params.offset + output_ms * params.velocity;
        }
        return params.offset + params.fixed_length + (output_ms - params.base_length) * params.stretch_ratio;
    }

    double PitchBendCents(const NoteParams &params, double output_ms, int sample_rate) {
        if (params.pitch_step <= 0 || params.pitch_bend.size() < 2) {
            return 0.0;
        }
        const double position = output_ms * 0.001 * static_cast<double>(sample_rate) /
                                static_cast<double>(params.pitch_step);
        std::size_t index = 0;
        double fraction = 0.0;
        if (position > 0.0) {
            index = std::min(static_cast<std::size_t>(std::floor(position)), params.pitch_bend.size() - 2);
            fraction = std::min(1.0, position - static_cast<double>(index));
        }
        return params.pitch_bend[index] * (1.0 - fraction) + params.pitch_bend[index + 1] * fraction;
    }

    FramePosition LocateFrame(double time_ms, double frame_period_ms, std::size_t frame_count) {
        const std::size_t last = frame_count - 1;
        const double position = time_ms / frame_period_ms;
        FramePosition result;
        if (position > 0.0) {
            result.left = std::min(static_cast<std::size_t>(std::floor(position)), last);
            result.fraction = position - static_cast<double>(result.left);
        }
        result.right = std::min(result.left + 1, last);
        return result;
    }

    double SteadyMeanF0(std::span<const double> f0) {
        double sum = 0.0;
        double weight_sum = 0.0;
        for (std::size_t i = 0; i < f0.size(); ++i) {
            const double value = f0[i];
            if (value >= 1200.0 || value <= 55.0) {
                continue;
            }

            double weight = 1.0;
            for (std::size_t j = 0; j <= 5; ++j) {
                if (i > j) {
                    const double difference = f0[i - j - 1] - value;
                    weight *= value / (value + difference * difference);
                } else {
                    weight *= 1.0 / (1.0 + value);
                }
            }
            sum += value * weight;
            weight_sum += weight;
        }
        return weight_sum > 0.0 ? sum / weight_sum : 0.0;
    }

    void CenterF0(std::span<double> f0, double target_f0) {
        const double mean = SteadyMeanF0(f0);
        for (double &value: f0) {
            if (value != 0.0) {
                value = mean == 0.0 ? target_f0 : value * (target_f0 / mean);
            }
        }
    }

}// namespace lessampler
