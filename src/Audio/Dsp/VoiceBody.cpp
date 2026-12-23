/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Audio/Dsp/VoiceBody.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <vector>

#include "Audio/Dsp/Biquad.h"
#include "Audio/Dsp/Fft.h"

namespace lessampler {

    namespace {

        constexpr std::size_t fft_size = 2048;
        // Below this the shelf reaches the first two harmonics of a sung note.
        constexpr double shelf_hz = 700.0;
        constexpr double split_hz = 1000.0;
        constexpr double low_hz = 50.0;
        constexpr double high_hz = 5000.0;
        // Quieter frames are breaths, consonants and note ends.
        constexpr double loud_range = 0.01;

        // Mean power spectrum of the loud frames; empty for silence.
        std::vector<double> loud_spectrum(std::span<const double> interleaved, std::size_t channels) {
            const std::size_t frames = interleaved.size() / channels;
            if (frames < fft_size) {
                return {};
            }
            const std::size_t count = (frames - fft_size) / fft_size + 1;
            const auto sample = [&](std::size_t frame) {
                double sum = 0.0;
                for (std::size_t channel = 0; channel < channels; ++channel) {
                    const double value = interleaved[frame * channels + channel];
                    sum += std::isfinite(value) ? value : 0.0;
                }
                return sum;
            };

            std::vector<double> energy(count, 0.0);
            for (std::size_t block = 0; block < count; ++block) {
                for (std::size_t i = 0; i < fft_size; ++i) {
                    const double value = sample(block * fft_size + i);
                    energy[block] += value * value;
                }
            }
            const double loudest = *std::ranges::max_element(energy);
            if (loudest <= 1e-9) {
                return {};
            }

            const Fft fft(fft_size);
            std::vector<std::complex<double>> buffer(fft_size);
            std::vector<double> power(fft_size / 2 + 1, 0.0);
            for (std::size_t block = 0; block < count; ++block) {
                if (energy[block] < loud_range * loudest) {
                    continue;
                }
                for (std::size_t i = 0; i < fft_size; ++i) {
                    const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                                                               static_cast<double>(fft_size));
                    buffer[i] = window * sample(block * fft_size + i);
                }
                fft.Forward(buffer);
                for (std::size_t bin = 0; bin < power.size(); ++bin) {
                    power[bin] += std::norm(buffer[bin]);
                }
            }
            return power;
        }

        double alpha_ratio_db(const std::vector<double> &power, int sample_rate, double gain_db) {
            Biquad shelf;
            shelf.SetLowShelf(sample_rate, shelf_hz, gain_db);
            double low = 0.0;
            double high = 0.0;
            for (std::size_t bin = 0; bin < power.size(); ++bin) {
                const double frequency = static_cast<double>(bin) * sample_rate / static_cast<double>(fft_size);
                if (frequency < low_hz || frequency >= high_hz) {
                    continue;
                }
                (frequency < split_hz ? low : high) += power[bin] * shelf.PowerAt(sample_rate, frequency);
            }
            return 10.0 * std::log10((high + 1e-12) / (low + 1e-12));
        }

    }// namespace

    double VoiceBody::Shortfall(std::span<const double> interleaved, int sample_rate, int channels, double target_db,
                                double max_gain_db) {
        if (interleaved.empty() || channels <= 0 || max_gain_db <= 0.0 || sample_rate <= 2.0 * split_hz) {
            return 0.0;
        }
        const auto power = loud_spectrum(interleaved, static_cast<std::size_t>(channels));
        if (power.empty() || alpha_ratio_db(power, sample_rate, 0.0) <= target_db) {
            return 0.0;
        }
        if (alpha_ratio_db(power, sample_rate, max_gain_db) >= target_db) {
            return max_gain_db;
        }
        // The ratio falls steadily with the gain.
        double low = 0.0;
        double high = max_gain_db;
        for (int step = 0; step < 12; ++step) {
            const double middle = 0.5 * (low + high);
            (alpha_ratio_db(power, sample_rate, middle) > target_db ? low : high) = middle;
        }
        return high;
    }

    double VoiceBody::Process(std::span<double> interleaved, int sample_rate, int channels, double target_db,
                              double max_gain_db) {
        const double gain_db = Shortfall(interleaved, sample_rate, channels, target_db, max_gain_db);
        if (gain_db <= 0.0) {
            return 0.0;
        }
        const auto channel_count = static_cast<std::size_t>(channels);
        for (std::size_t channel = 0; channel < channel_count; ++channel) {
            Biquad shelf;
            shelf.SetLowShelf(sample_rate, shelf_hz, gain_db);
            for (std::size_t index = channel; index < interleaved.size(); index += channel_count) {
                interleaved[index] = shelf.Process(interleaved[index]);
            }
        }
        return gain_db;
    }

}// namespace lessampler
