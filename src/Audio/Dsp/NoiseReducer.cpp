/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Audio/Dsp/NoiseReducer.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "Audio/Dsp/Fft.h"

namespace lessampler {

    namespace {

        constexpr double kWindowSeconds = 0.040;
        constexpr double kCleanSnrDb = 40.0;
        constexpr double kNoisySnrDb = 32.0;
        // Below this the quietest frames are most likely voice, not noise.
        constexpr double kMinimumSnrDb = 8.0;
        // Background noise is steady and lasts. In a sample that is cut tight,
        // the quietest frames are a consonant or the end of the vowel.
        constexpr double kMaximumSpreadDb = 6.0;
        constexpr double kFloorRangeDb = 6.0;
        constexpr double kMinimumFloorSeconds = 0.3;
        constexpr double kMaximumReductionDb = 20.0;
        constexpr double kQuietFraction = 0.10;
        constexpr std::size_t kMinimumQuietFrames = 6;
        constexpr double kSnrMemory = 0.98;
        constexpr double kSilencePower = 1e-14;

        using Spectrum = std::vector<std::complex<double>>;

        double median(std::vector<double> values) {
            const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
            std::ranges::nth_element(values, middle);
            return *middle;
        }

        double decibels(double power_ratio) { return 10.0 * std::log10(power_ratio); }

        // Log-spectral amplitude gain for an a priori and a posteriori SNR.
        double log_mmse_gain(double prior, double posterior) {
            const double wiener = prior / (1.0 + prior);
            const double v = std::clamp(wiener * posterior, 1e-8, 500.0);
            return wiener * std::exp(-0.5 * std::expint(-v));
        }

    }// namespace

    std::vector<double> ReduceNoise(std::span<const double> samples, int sample_rate) {
        std::vector<double> result(samples.begin(), samples.end());
        if (sample_rate <= 0) {
            return result;
        }
        std::size_t size = 256;
        while (static_cast<double>(size) < kWindowSeconds * sample_rate) {
            size *= 2;
        }
        if (samples.size() < 4 * size) {
            return result;
        }

        const std::size_t hop = size / 4;
        const std::size_t bins = size / 2 + 1;
        const std::size_t frames = samples.size() / hop + 4;
        const Fft fft(size);
        std::vector<double> window(size);
        for (std::size_t i = 0; i < size; ++i) {
            // Square-root Hann: applied before and after, the overlaps sum to 2.
            window[i] = std::sin(std::numbers::pi * (static_cast<double>(i) + 0.5) / static_cast<double>(size));
        }
        const auto frame_start = [&](std::size_t frame) {
            return static_cast<std::int64_t>(frame * hop) - static_cast<std::int64_t>(size - hop);
        };
        const auto inside = [&](std::int64_t index) {
            return index >= 0 && index < static_cast<std::int64_t>(samples.size());
        };
        const auto analyze = [&](std::size_t frame, Spectrum &spectrum) {
            const auto start = frame_start(frame);
            for (std::size_t i = 0; i < size; ++i) {
                const auto index = start + static_cast<std::int64_t>(i);
                const double value = inside(index) ? samples[static_cast<std::size_t>(index)] : 0.0;
                spectrum[i] = std::isfinite(value) ? value * window[i] : 0.0;
            }
            fft.Forward(spectrum);
        };

        // Frame powers. Digital silence and frames across an edge say nothing
        // about the noise of the recording.
        struct Frame {
            std::size_t index;
            double power;
        };
        std::vector<Frame> ranked;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const auto start = frame_start(frame);
            if (!inside(start) || !inside(start + static_cast<std::int64_t>(size) - 1)) {
                continue;
            }
            double power = 0.0;
            for (const double value: samples.subspan(static_cast<std::size_t>(start), size)) {
                power += std::isfinite(value) ? value * value : 0.0;
            }
            power /= static_cast<double>(size);
            if (power > kSilencePower) {
                ranked.push_back({frame, power});
            }
        }
        if (ranked.size() < 2 * kMinimumQuietFrames) {
            return result;
        }
        std::ranges::sort(ranked, {}, &Frame::power);
        const std::size_t quiet = std::max(
                kMinimumQuietFrames, static_cast<std::size_t>(kQuietFraction * static_cast<double>(ranked.size())));
        const double loud = ranked[ranked.size() * 9 / 10].power;
        const double floor = ranked[quiet / 2].power;
        const double snr_db = decibels(loud / floor);
        const double strength = std::clamp((kCleanSnrDb - snr_db) / (kCleanSnrDb - kNoisySnrDb), 0.0, 1.0);
        if (strength <= 0.0 || snr_db < kMinimumSnrDb) {
            return result;
        }
        const auto at_floor = std::ranges::count_if(
                ranked, [&](const Frame &frame) { return decibels(frame.power / floor) <= kFloorRangeDb; });
        if (decibels(ranked[quiet - 1].power / ranked.front().power) > kMaximumSpreadDb ||
            static_cast<double>(at_floor) * static_cast<double>(hop) < kMinimumFloorSeconds * sample_rate) {
            return result;
        }

        Spectrum spectrum(size);
        std::vector<std::vector<double>> powers(bins);
        for (std::size_t i = 0; i < quiet; ++i) {
            analyze(ranked[i].index, spectrum);
            for (std::size_t bin = 0; bin < bins; ++bin) {
                powers[bin].push_back(std::norm(spectrum[bin]));
            }
        }
        std::vector<double> noise(bins);
        for (std::size_t bin = 0; bin < bins; ++bin) {
            // The power of noise in one bin is exponential: mean = median / ln 2.
            noise[bin] = std::max(median(std::move(powers[bin])) / std::numbers::ln2, 1e-20);
        }

        const double floor_gain = std::pow(10.0, -kMaximumReductionDb * strength / 20.0);
        const double minimum_prior = floor_gain * floor_gain;
        std::vector<double> clean_power(bins, 0.0);
        std::ranges::fill(result, 0.0);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            analyze(frame, spectrum);
            for (std::size_t bin = 0; bin < bins; ++bin) {
                const double power = std::norm(spectrum[bin]);
                const double posterior = std::min(power / noise[bin], 1e6);
                const double prior = std::max(minimum_prior, kSnrMemory * clean_power[bin] / noise[bin] +
                                                                     (1.0 - kSnrMemory) * std::max(0.0, posterior - 1.0));
                const double gain = std::clamp(log_mmse_gain(prior, posterior), floor_gain, 1.0);
                clean_power[bin] = gain * gain * power;
                spectrum[bin] *= gain;
                if (bin > 0 && bin + 1 < bins) {
                    spectrum[size - bin] *= gain;
                }
            }
            fft.Inverse(spectrum);
            const auto start = frame_start(frame);
            for (std::size_t i = 0; i < size; ++i) {
                const auto index = start + static_cast<std::int64_t>(i);
                if (inside(index)) {
                    result[static_cast<std::size_t>(index)] += 0.5 * spectrum[i].real() * window[i];
                }
            }
        }
        return result;
    }

}// namespace lessampler
