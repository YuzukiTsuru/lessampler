/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Audio/NoteLeveler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Audio/Dsp/Biquad.h"
#include "Audio/Level.h"
#include "Core/Log.h"

namespace lessampler {

    namespace {

        constexpr double kPeakReference = 0.5;
        // About what an average vowel measures with its peak at the reference.
        constexpr double kTargetLevel = 0.18;
        constexpr double kMaximumChange = 3.9811;// 12 dB
        constexpr double kMinimumPartMs = 40.0;
        constexpr double kQuietestHead = 0.1778;// -15 dB
        // A CV sample starts with its consonant: unsteady, unlike the end of a
        // nasal or vowel, and only louder from there.
        constexpr double kUnsteadyHead = 3.9811;// 6 dB, as power
        constexpr double kRisingHead = 0.3981;  // -8 dB
        constexpr double kRisingDip = 0.5;      // -3 dB, as power
        constexpr double kOpeningSeconds = 0.005;
        constexpr double kSilentOpening = 0.5012;// -6 dB
        // The previous vowel fills about this much of the fixed part.
        constexpr double kHeadFraction = 0.4;
        // Least power of the own vowel next to its level, and most hiss in it.
        constexpr double kVowelPower = 0.0631;// -12 dB
        constexpr double kVowelHiss = 0.5;
        constexpr double kVowelChange = 0.7;
        constexpr double kVoicedCorrelation = 0.75;
        constexpr double kWindowSeconds = 0.020;
        constexpr double kGatePower = 0.1;// -10 dB

        constexpr double kFrameSeconds = 0.005;
        // How far slow level changes inside a vowel are undone.
        constexpr double kEvenness = 0.6;
        constexpr double kEvenSeconds = 0.120;
        constexpr double kMaximumEvening = 1.5849;// 4 dB
        // Highest level of a 10 ms window, for voice and for hiss.
        constexpr double kVoiceCeiling = 1.2589;// +2 dB
        constexpr double kHissCeiling = 0.5012; // -6 dB
        constexpr double kHissHz = 4000.0;

        // K-weighting (ITU-R BS.1770): a high-pass and a +4 dB high shelf,
        // written as a -4 dB low shelf with the gain made up.
        class LoudnessFilter {
        public:
            explicit LoudnessFilter(int sample_rate) {
                high_pass_.SetHighPass(sample_rate, 38.0, 0.5);
                shelf_.SetLowShelf(sample_rate, 1500.0, -4.0);
            }

            double Process(double value) {
                return 1.5848931924611136 * shelf_.Process(high_pass_.Process(std::isfinite(value) ? value : 0.0));
            }

        private:
            Biquad high_pass_;
            Biquad shelf_;
        };

        // Moving average over 2 * radius + 1 values, shorter at the ends.
        std::vector<double> smooth(const std::vector<double> &values, std::size_t radius) {
            std::vector<double> result(values.size());
            for (std::size_t i = 0; i < values.size(); ++i) {
                const std::size_t begin = i > radius ? i - radius : 0;
                const std::size_t end = std::min(values.size(), i + radius + 1);
                double sum = 0.0;
                for (std::size_t k = begin; k < end; ++k) {
                    sum += values[k];
                }
                result[i] = sum / static_cast<double>(end - begin);
            }
            return result;
        }

        // Whether the middle of the span repeats at a pitch of 70 to 1000 Hz.
        bool is_voiced(std::span<const double> source, int sample_rate) {
            // A breathy vowel hisses above its voice, a breath has none below.
            std::vector<double> samples(source.begin(), source.end());
            Biquad high_pass;
            Biquad low_pass;
            high_pass.SetHighPass(sample_rate, 80.0);
            low_pass.SetLowPass(sample_rate, 1000.0);
            for (double &value: samples) {
                value = low_pass.Process(high_pass.Process(std::isfinite(value) ? value : 0.0));
            }
            // 8 kHz is enough to find a pitch and keeps the search cheap.
            const auto step = std::max<std::size_t>(1, static_cast<std::size_t>(sample_rate) / 8000);
            std::vector<double> low;
            low.reserve(samples.size() / step);
            for (std::size_t start = 0; start + step <= samples.size(); start += step) {
                double sum = 0.0;
                for (const double value: std::span(samples).subspan(start, step)) {
                    sum += std::isfinite(value) ? value : 0.0;
                }
                low.push_back(sum / static_cast<double>(step));
            }

            const double rate = static_cast<double>(sample_rate) / static_cast<double>(step);
            const auto longest = static_cast<std::size_t>(rate / 70.0);
            const auto shortest = std::max<std::size_t>(2, static_cast<std::size_t>(rate / 1000.0));
            const auto window = std::min(static_cast<std::size_t>(0.030 * rate),
                                         low.size() > longest ? low.size() - longest : 0);
            if (window < shortest) {
                return false;
            }
            const std::size_t start = (low.size() - longest - window) / 2;
            const auto correlation = [&](std::size_t lag) {
                double cross = 0.0;
                double energy = 0.0;
                double lagged_energy = 0.0;
                for (std::size_t i = start; i < start + window; ++i) {
                    cross += low[i] * low[i + lag];
                    energy += low[i] * low[i];
                    lagged_energy += low[i + lag] * low[i + lag];
                }
                const double scale = std::sqrt(energy * lagged_energy);
                return scale > 0.0 ? cross / scale : 0.0;
            };
            // Leave the main lobe around lag 0 first.
            std::size_t lag = 1;
            while (lag <= longest && correlation(lag) > 0.0) {
                ++lag;
            }
            for (lag = std::max(lag, shortest); lag <= longest; ++lag) {
                if (correlation(lag) >= kVoicedCorrelation) {
                    return true;
                }
            }
            return false;
        }

    }// namespace

    double SustainedLevel(std::span<const double> samples, int sample_rate) {
        if (samples.empty() || sample_rate <= 0) {
            return 0.0;
        }
        const auto window = std::clamp<std::size_t>(static_cast<std::size_t>(kWindowSeconds * sample_rate), 1,
                                                    samples.size());
        LoudnessFilter filter(sample_rate);

        std::vector<double> powers;
        powers.reserve(samples.size() / window);
        for (std::size_t start = 0; start + window <= samples.size(); start += window) {
            double sum = 0.0;
            for (const double value: samples.subspan(start, window)) {
                const double weighted = filter.Process(value);
                sum += weighted * weighted;
            }
            powers.push_back(sum / static_cast<double>(window));
        }

        const double gate = kGatePower * std::ranges::max(powers);
        double sum = 0.0;
        std::size_t count = 0;
        for (const double power: powers) {
            if (power >= gate) {
                sum += power;
                ++count;
            }
        }
        return std::sqrt(sum / static_cast<double>(count));
    }

    void LevelNote(std::span<double> samples, int sample_rate, double sustain_start_ms, double volume) {
        const double peak = Peak(samples);
        if (peak == 0.0) {
            LOG_WARN << "Max AMP is Zero.";
            std::ranges::fill(samples, 0.0);
            return;
        }

        const double reference = kPeakReference / peak;
        const auto write = [&](const auto &gain) {
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const double value = samples[i];
                samples[i] = std::isfinite(value) ? std::clamp(value * gain(i) * volume, -1.0, 1.0) : 0.0;
            }
        };
        const auto index = [&](double ms) {
            return std::min(samples.size(),
                            static_cast<std::size_t>(std::max(0.0, ms) * 0.001 * std::max(0, sample_rate)));
        };

        const auto shortest = std::max<std::size_t>(1, index(kMinimumPartMs));
        auto start = index(sustain_start_ms);
        if (samples.size() - start < shortest) {
            start = 0;
        }
        const std::span<const double> sustain = samples.subspan(start);
        const std::span<const double> head = samples.first(
                static_cast<std::size_t>(kHeadFraction * static_cast<double>(start)));
        const bool voiced = is_voiced(sustain, sample_rate);
        const bool voiced_head = head.size() >= shortest && is_voiced(head, sample_rate);
        const double level = SustainedLevel(sustain, sample_rate);
        if ((!voiced && !voiced_head) || !(level > 0.0)) {
            write([&](std::size_t) { return reference; });
            return;
        }

        const auto toward_target = [&](double measured) {
            return std::clamp(kTargetLevel / measured, reference / kMaximumChange, reference * kMaximumChange);
        };

        // Loudness and hiss per frame, from 10 ms windows.
        const auto hop = std::max<std::size_t>(1, static_cast<std::size_t>(kFrameSeconds * sample_rate));
        const std::size_t frames = samples.size() / hop + 1;
        std::vector<double> power(frames, 0.0);
        std::vector<double> hiss(frames, 0.0);
        LoudnessFilter loudness(sample_rate);
        Biquad high_pass;
        high_pass.SetHighPass(sample_rate, kHissHz);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const double weighted = loudness.Process(samples[i]);
            const double high = high_pass.Process(weighted);
            power[i / hop] += weighted * weighted / static_cast<double>(hop);
            hiss[i / hop] += high * high / static_cast<double>(hop);
        }
        power = smooth(power, 1);
        hiss = smooth(hiss, 1);

        // A far quieter head that rises out of silence is the lead-in of a note
        // after a rest. The end of a nasal or vowel is there from the start.
        const double loudness_head = voiced_head ? SustainedLevel(head, sample_rate) : 0.0;
        const auto opening = head.first(std::min(head.size(), static_cast<std::size_t>(kOpeningSeconds * sample_rate)));
        const bool lead_in = voiced && loudness_head < kQuietestHead * level &&
                             RootMeanSquare(opening) < kSilentOpening * RootMeanSquare(head);
        const auto head_power = std::span<const double>(power).first(head.size() / hop);
        const auto after_head = std::span<const double>(power).subspan(head.size() / hop, (start - head.size()) / hop);
        const bool rises = voiced && voiced_head && loudness_head < kRisingHead * level && !after_head.empty() &&
                           std::ranges::max(head_power) > kUnsteadyHead * std::ranges::min(head_power) &&
                           std::ranges::min(after_head) > kRisingDip * loudness_head * loudness_head;
        const double head_level = lead_in || rises ? 0.0 : loudness_head;
        const double head_gain = head_level > 0.0 ? toward_target(head_level) : toward_target(level);
        // A breath after a vowel keeps its recorded distance to that vowel.
        const double sustain_gain = voiced ? toward_target(level) : head_gain;

        const auto slow_power = smooth(power, static_cast<std::size_t>(0.5 * kEvenSeconds / kFrameSeconds));

        const auto start_frame = start / hop;
        const auto head_frame = head.size() / hop;
        // The own vowel starts well before the fixed part ends, and has to be
        // at its level there: after the consonant, or without one at a usual
        // place for the change from vowel to vowel.
        auto vowel_frame = start_frame;
        while (vowel_frame > head_frame && power[vowel_frame - 1] > kVowelPower * level * level &&
               hiss[vowel_frame - 1] < kVowelHiss * power[vowel_frame - 1]) {
            --vowel_frame;
        }
        vowel_frame = std::clamp(vowel_frame, static_cast<std::size_t>(kVowelChange * static_cast<double>(start_frame)),
                                 start_frame);
        std::vector<double> gains(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            const double position = i >= vowel_frame  ? 1.0
                                    : i <= head_frame ? 0.0
                                                      : static_cast<double>(i - head_frame) /
                                                                static_cast<double>(vowel_frame - head_frame);
            double gain = std::exp(std::lerp(std::log(head_gain), std::log(sustain_gain), position));
            const double slow = std::sqrt(slow_power[i]);
            if (voiced && i >= start_frame && slow > 0.0) {
                gain *= std::clamp(std::pow(level / slow, kEvenness), 1.0 / kMaximumEvening, kMaximumEvening);
            }
            const double current = std::sqrt(power[i]);
            if (current > 0.0) {
                const double hissing = std::clamp((hiss[i] / power[i] - 0.3) / 0.4, 0.0, 1.0);
                const double ceiling = kTargetLevel * std::lerp(kVoiceCeiling, kHissCeiling, hissing);
                gain = std::min(gain, ceiling / current);
            }
            gains[i] = gain;
        }
        // Hold every reduction for a frame on both sides, then round the steps.
        std::vector<double> held(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            held[i] = std::min({gains[i > 0 ? i - 1 : 0], gains[i], gains[std::min(i + 1, frames - 1)]});
        }
        held = smooth(smooth(held, 1), 1);
        write([&](std::size_t i) {
            const double position = std::max(0.0, static_cast<double>(i) / static_cast<double>(hop) - 0.5);
            const auto left = std::min(static_cast<std::size_t>(position), frames - 1);
            const auto right = std::min(left + 1, frames - 1);
            return std::lerp(held[left], held[right], position - static_cast<double>(left));
        });
    }

}// namespace lessampler
