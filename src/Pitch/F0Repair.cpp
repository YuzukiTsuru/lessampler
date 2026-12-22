/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Pitch/F0Repair.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <span>
#include <vector>

#include "Audio/Dsp/Biquad.h"

namespace lessampler {

    namespace {

        // Half of the voiced frames must lie this close to the median.
        constexpr double kSteadySemitones = 1.5;
        constexpr double kOctaveTolerance = 1.5;
        constexpr double kOutlierSemitones = 5.0;
        constexpr double kForeignSemitones = 8.0;
        constexpr double kLongestJumpMs = 60.0;
        constexpr double kLongestGapMs = 20.0;
        constexpr double kShortestVoicedMs = 15.0;
        constexpr double kVoiceSimilarity = 0.8;
        constexpr double kBreathSimilarity = 0.45;
        constexpr double kBreathLowSimilarity = 0.6;
        constexpr double kBreathReachMs = 250.0;
        // A breath stays below the first level and falls below the second.
        constexpr double kBreathCeiling = 0.3981;// -8 dB
        constexpr double kBreathLevel = 0.2512;  // -12 dB
        constexpr double kShortestBreathMs = 40.0;

        double semitones(double f0, double reference) { return 12.0 * std::log2(f0 / reference); }

        double median(std::vector<double> values) {
            const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
            std::ranges::nth_element(values, middle);
            return *middle;
        }

        // Interpolate [begin, end) in log frequency between its neighbours.
        void bridge(std::vector<double> &f0, std::size_t begin, std::size_t end) {
            const double left = std::log(f0[begin - 1]);
            const double right = std::log(f0[end]);
            const auto span = static_cast<double>(end - begin + 1);
            for (std::size_t i = begin; i < end; ++i) {
                f0[i] = std::exp(left + (right - left) * static_cast<double>(i - begin + 1) / span);
            }
        }

        // Call visit(begin, end) for each run of frames that satisfies test.
        template<typename Test, typename Visit>
        void for_each_run(std::size_t count, const Test &test, const Visit &visit) {
            for (std::size_t begin = 0; begin < count;) {
                if (!test(begin)) {
                    ++begin;
                    continue;
                }
                std::size_t end = begin;
                while (end < count && test(end)) {
                    ++end;
                }
                visit(begin, end);
                begin = end;
            }
        }

        // How well a stretch repeats after the best lag in a range, up to 1.
        double similarity_at(std::span<const double> samples, std::size_t begin, std::size_t length,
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

    }// namespace

    void RepairF0Track(F0Track &track) {
        auto &f0 = track.f0;
        std::vector<double> voiced;
        std::ranges::copy_if(f0, std::back_inserter(voiced), [](double value) { return value > 0.0; });
        if (voiced.size() < 10 || !(track.frame_period > 0.0)) {
            return;
        }
        const double reference = median(voiced);
        for (double &value: voiced) {
            value = std::abs(semitones(value, reference));
        }
        if (median(voiced) > kSteadySemitones) {
            return;
        }
        const auto milliseconds = [&](std::size_t frames) { return static_cast<double>(frames) * track.frame_period; };

        for (double &value: f0) {
            if (value <= 0.0) {
                continue;
            }
            const double octaves = std::round(semitones(value, reference) / 12.0);
            if (octaves != 0.0 && std::abs(semitones(value, reference) - 12.0 * octaves) <= kOctaveTolerance) {
                value *= std::exp2(-octaves);
            }
        }

        const auto off_pitch = [&](std::size_t i) {
            return f0[i] > 0.0 && std::abs(semitones(f0[i], reference)) > kOutlierSemitones;
        };
        for_each_run(f0.size(), off_pitch, [&](std::size_t begin, std::size_t end) {
            if (milliseconds(end - begin) > kLongestJumpMs) {
                // Too long for a tracking slip: hum or noise if it is far
                // away, otherwise possibly a real glide.
                for (std::size_t i = begin; i < end; ++i) {
                    if (std::abs(semitones(f0[i], reference)) > kForeignSemitones) {
                        f0[i] = 0.0;
                    }
                }
                return;
            }
            const bool left = begin > 0 && f0[begin - 1] > 0.0;
            const bool right = end < f0.size() && f0[end] > 0.0;
            if (left && right) {
                bridge(f0, begin, end);
            } else {
                // The edge of a voiced part: hold its pitch. A run on its own
                // is noise, not voice.
                const double value = left ? f0[begin - 1] : right ? f0[end]
                                                                  : 0.0;
                std::fill(f0.begin() + static_cast<std::ptrdiff_t>(begin), f0.begin() + static_cast<std::ptrdiff_t>(end),
                          value);
            }
        });

        for_each_run(f0.size(), [&](std::size_t i) { return f0[i] <= 0.0; }, [&](std::size_t begin, std::size_t end) {
            if (begin > 0 && end < f0.size() && milliseconds(end - begin) <= kLongestGapMs) {
                bridge(f0, begin, end);
            } });
        for_each_run(f0.size(), [&](std::size_t i) { return f0[i] > 0.0; }, [&](std::size_t begin, std::size_t end) {
            if (milliseconds(end - begin) < kShortestVoicedMs) {
                std::fill(f0.begin() + static_cast<std::ptrdiff_t>(begin), f0.begin() + static_cast<std::ptrdiff_t>(end),
                          0.0);
            } });
    }

    void UnvoiceBreaths(F0Track &track, std::span<const double> samples, int sample_rate) {
        auto &f0 = track.f0;
        if (sample_rate <= 0 || !(track.frame_period > 0.0)) {
            return;
        }
        // The voice bar of a voiced consonant shows up below its hiss.
        std::vector<double> low_band(samples.begin(), samples.end());
        Biquad high_pass;
        Biquad low_pass;
        high_pass.SetHighPass(sample_rate, 80.0);
        low_pass.SetLowPass(sample_rate, 1000.0);
        for (double &value: low_band) {
            value = low_pass.Process(high_pass.Process(value));
        }

        struct Frame {
            double level = 0.0;
            double similarity = 1.0;
            double low_similarity = 1.0;
        };
        std::vector<Frame> frames(f0.size());
        for (std::size_t i = 0; i < f0.size(); ++i) {
            if (!(f0[i] > 0.0) || f0[i] >= 0.25 * sample_rate) {
                continue;
            }
            const auto period = static_cast<std::size_t>(std::lround(sample_rate / f0[i]));
            const auto center = static_cast<std::size_t>(static_cast<double>(i) * track.frame_period * 0.001 * sample_rate);
            const std::size_t length = 3 * period;
            const std::size_t slack = std::max<std::size_t>(1, period / 20);// The tracked period may be a little off.
            if (center < 2 * period || center + 2 * period + slack >= samples.size()) {
                continue;
            }
            const std::size_t begin = center - 2 * period;
            const auto stretch = samples.subspan(begin, length);
            frames[i].level = std::sqrt(std::inner_product(stretch.begin(), stretch.end(), stretch.begin(), 0.0) /
                                        static_cast<double>(length));
            frames[i].similarity = similarity_at(samples, begin, length, period - slack, period + slack);
            frames[i].low_similarity = similarity_at(low_band, begin, length, period - slack, period + slack);
        }

        // Compare with the voice next to the breath. A level for the whole
        // recording says little, as trackers also find voice in its silence.
        const auto reach = static_cast<std::size_t>(kBreathReachMs / track.frame_period);
        std::vector<double> voice(f0.size(), 0.0);
        for (std::size_t i = 0; i < f0.size(); ++i) {
            const std::size_t end = std::min(f0.size(), i + reach + 1);
            for (std::size_t k = i > reach ? i - reach : 0; k < end; ++k) {
                if (f0[k] > 0.0 && frames[k].similarity > kVoiceSimilarity) {
                    voice[i] = std::max(voice[i], frames[k].level);
                }
            }
        }

        const auto breath = [&](std::size_t i) {
            return f0[i] > 0.0 && frames[i].similarity < kBreathSimilarity &&
                   frames[i].low_similarity < kBreathLowSimilarity &&
                   (voice[i] == 0.0 || frames[i].level < kBreathCeiling * voice[i]);
        };
        for_each_run(f0.size(), breath, [&](std::size_t begin, std::size_t end) {
            bool deep = false;
            for (std::size_t i = begin; i < end; ++i) {
                deep = deep || voice[i] == 0.0 || frames[i].level < kBreathLevel * voice[i];
            }
            if (deep && static_cast<double>(end - begin) * track.frame_period >= kShortestBreathMs) {
                std::fill(f0.begin() + static_cast<std::ptrdiff_t>(begin), f0.begin() + static_cast<std::ptrdiff_t>(end),
                          0.0);
            }
        });
    }

}// namespace lessampler
