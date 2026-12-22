/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/World/BreathyVoice.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Audio/Dsp/Biquad.h"
#include "Pitch/Periodicity.h"

namespace lessampler {

    namespace {

        constexpr double kLowHz = 1000.0;
        constexpr double kHighHz = 3000.0;
        // Full effect from kLowHz on, none below this.
        constexpr double kFadeHz = 600.0;
        // Clear voice repeats better than the first value; below the second
        // the measured air is used in full.
        constexpr double kClearSimilarity = 0.8;
        constexpr double kBreathySimilarity = 0.5;

    }// namespace

    void RestoreBreathyVoice(std::span<const double> samples, WorldModel &model) {
        if (model.fs <= 0 || model.fft_size <= 0 || !(model.frame_period > 0.0)) {
            return;
        }
        std::vector<double> band(samples.begin(), samples.end());
        Biquad high_pass;
        Biquad low_pass;
        high_pass.SetHighPass(model.fs, kLowHz);
        low_pass.SetLowPass(model.fs, kHighHz);
        for (double &value: band) {
            value = low_pass.Process(high_pass.Process(value));
        }

        const double bin_hz = static_cast<double>(model.fs) / model.fft_size;
        const auto frames = std::min(model.f0.size(), model.aperiodicity.rows());
        for (std::size_t i = 0; i < frames; ++i) {
            const double f0 = model.f0[i];
            if (!(f0 > 0.0) || f0 >= 0.25 * model.fs) {
                continue;
            }
            const auto period = static_cast<std::size_t>(std::lround(model.fs / f0));
            const auto center = static_cast<std::size_t>(static_cast<double>(i) * model.frame_period * 0.001 * model.fs);
            const std::size_t slack = std::max<std::size_t>(1, period / 20);
            if (center < 2 * period || center + 2 * period + slack >= band.size()) {
                continue;
            }
            const double similarity = PeriodSimilarity(band, center - 2 * period, 3 * period, period - slack, period + slack);
            const double weight = std::clamp((kClearSimilarity - similarity) / (kClearSimilarity - kBreathySimilarity), 0.0, 1.0);
            if (weight == 0.0) {
                continue;
            }
            // The similarity is the periodic share of the power, and WORLD's
            // aperiodicity the amplitude of the rest.
            const double air = weight * std::sqrt(1.0 - similarity);
            auto row = model.aperiodicity[i];
            const auto last = std::min(row.size(), static_cast<std::size_t>(kHighHz / bin_hz) + 1);
            for (auto bin = static_cast<std::size_t>(kFadeHz / bin_hz); bin < last; ++bin) {
                const double amount = std::clamp((static_cast<double>(bin) * bin_hz - kFadeHz) / (kLowHz - kFadeHz), 0.0, 1.0);
                row[bin] = std::max(row[bin], amount * air);
            }
        }
    }

}// namespace lessampler
