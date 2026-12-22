/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/Neural/NeuralFeatures.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <numeric>

#include "Synthesis/Neural/MelSpectrogram.h"

namespace lessampler {

    namespace {

        double sample_f0(const F0Track &track, double time_ms, double fallback) {
            if (track.f0.empty()) {
                return fallback;
            }
            if (track.frame_period <= 0.0) {
                return track.f0.front();
            }
            const double position = time_ms / track.frame_period;
            if (position <= 0.0) {
                return track.f0.front();
            }
            const auto index = static_cast<std::size_t>(position);
            if (index + 1 >= track.f0.size()) {
                return track.f0.back();
            }
            const double fraction = position - static_cast<double>(index);
            const double left = track.f0[index];
            const double right = track.f0[index + 1];
            if (left > 0.0 && right > 0.0) {
                return left * (1.0 - fraction) + right * fraction;
            }
            // Zero marks an unvoiced frame, not a frequency. Interpolating
            // toward it would feed the vocoder a pitch dive at every
            // voicing boundary.
            return fraction < 0.5 ? left : right;
        }

    }// namespace

    float MelSilenceThreshold(const NeuralVocoderSpec &spec) {
        constexpr double threshold = -9.2;
        return static_cast<float>(spec.mel_base == MelBase::Log10 ? threshold / std::numbers::ln10 : threshold);
    }

    std::vector<double> PadToHop(std::span<const double> samples, int hop_size) {
        std::vector<double> padded(samples.begin(), samples.end());
        if (hop_size > 0) {
            const auto hop = static_cast<std::size_t>(hop_size);
            padded.resize((padded.size() + hop - 1) / hop * hop, 0.0);
        }
        return padded;
    }

    void FillUnvoicedF0(std::vector<float> &f0, std::span<const float> uv, std::size_t frames) {
        if (frames == 0 || f0.size() < frames || uv.size() < frames) {
            return;
        }

        std::size_t first_voiced = frames;
        std::size_t last_voiced = 0;
        for (std::size_t i = 0; i < frames; ++i) {
            if (uv[i] == 0.0f) {
                first_voiced = std::min(first_voiced, i);
                last_voiced = i;
            }
        }
        if (first_voiced == frames) {
            return;
        }

        for (std::size_t i = 0; i < first_voiced; ++i) {
            f0[i] = f0[first_voiced];
        }
        for (std::size_t i = last_voiced + 1; i < frames; ++i) {
            f0[i] = f0[last_voiced];
        }

        std::size_t previous = first_voiced;
        for (std::size_t i = first_voiced + 1; i <= last_voiced; ++i) {
            if (uv[i] == 0.0f) {
                if (i > previous + 1) {
                    const auto steps = static_cast<float>(i - previous);
                    for (std::size_t j = previous + 1; j < i; ++j) {
                        const float fraction = static_cast<float>(j - previous) / steps;
                        f0[j] = f0[previous] * (1.0f - fraction) + f0[i] * fraction;
                    }
                }
                previous = i;
            }
        }
    }

    std::vector<std::size_t> QuietCuts(std::span<const float> mel, std::size_t bins,
                                       std::size_t shortest, std::size_t longest) {
        const std::size_t frames = bins > 0 ? mel.size() / bins : 0;
        std::vector<double> loudness(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            const auto row = mel.subspan(i * bins, bins);
            loudness[i] = std::accumulate(row.begin(), row.end(), 0.0) / static_cast<double>(bins);
        }

        shortest = std::max<std::size_t>(shortest, 1);
        longest = std::max(longest, shortest);
        std::vector<std::size_t> cuts{0};
        while (frames - cuts.back() > longest) {
            // The loudest frame around a cut counts: a dip between two pulses
            // is not a pause.
            constexpr std::size_t reach = 3;
            std::size_t best = cuts.back() + longest;
            double quietest = std::numeric_limits<double>::infinity();
            for (std::size_t i = cuts.back() + shortest; i <= cuts.back() + longest; ++i) {
                const auto first = i - std::min(i, reach);
                const auto last = std::min(frames, i + reach + 1);
                const double loudest = *std::max_element(loudness.begin() + static_cast<std::ptrdiff_t>(first),
                                                         loudness.begin() + static_cast<std::ptrdiff_t>(last));
                if (loudest < quietest) {
                    quietest = loudest;
                    best = i;
                }
            }
            cuts.push_back(best);
        }
        cuts.push_back(frames);
        return cuts;
    }

    void BuildMelF0Track(const F0Track &track, std::size_t frames, std::vector<float> &f0,
                         std::vector<float> &uv, const NeuralVocoderSpec &spec) {
        f0.assign(frames, 0.0f);
        uv.assign(frames, 1.0f);
        if (track.f0.empty() || frames == 0) {
            return;
        }

        const double frame_ms = static_cast<double>(spec.hop_size) * 1000.0 /
                                static_cast<double>(spec.sample_rate);
        for (std::size_t i = 0; i < frames; ++i) {
            const double value = sample_f0(track, static_cast<double>(i) * frame_ms, 0.0);
            if (std::isfinite(value) && value > 0.0) {
                f0[i] = static_cast<float>(std::clamp(value, spec.f0_min, spec.f0_max));
                uv[i] = 0.0f;
            }
        }

        FillUnvoicedF0(f0, uv, frames);
    }

}// namespace lessampler
