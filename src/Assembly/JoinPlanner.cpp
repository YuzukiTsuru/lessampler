/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Assembly/JoinPlanner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <numeric>

namespace lessampler {

    namespace {

        constexpr double kMinimumF0 = 70.0;
        constexpr double kMaximumF0 = 1000.0;
        // Normalized autocorrelation above which a window counts as voiced.
        constexpr double kVoicedCorrelation = 0.6;
        constexpr double kSilenceRms = 1e-4;
        constexpr double kPitchWindowMs = 30.0;
        constexpr double kMaximumLevelStepDb = 6.0;
        constexpr double kLevelGlideMs = 120.0;

        // samples[index], or silence outside the buffer.
        double at(std::span<const double> samples, std::int64_t index) {
            return index >= 0 && index < static_cast<std::int64_t>(samples.size())
                           ? samples[static_cast<std::size_t>(index)]
                           : 0.0;
        }

        double window_rms(std::span<const double> samples, std::int64_t start, std::int64_t length) {
            double sum = 0.0;
            for (std::int64_t i = 0; i < length; ++i) {
                const double value = at(samples, start + i);
                sum += value * value;
            }
            return length > 0 ? std::sqrt(sum / static_cast<double>(length)) : 0.0;
        }

        double correlation(std::span<const double> a, std::int64_t a_start, std::span<const double> b,
                           std::int64_t b_start, std::int64_t length) {
            double cross = 0.0;
            double energy_a = 0.0;
            double energy_b = 0.0;
            for (std::int64_t i = 0; i < length; ++i) {
                const double left = at(a, a_start + i);
                const double right = at(b, b_start + i);
                cross += left * right;
                energy_a += left * left;
                energy_b += right * right;
            }
            const double energy = std::sqrt(energy_a * energy_b);
            return energy > 0.0 ? cross / energy : 0.0;
        }

        // Correlates one window with many windows of another signal. The energy of
        // every window comes from a running sum, so a score costs one dot product.
        class WindowSearch {
        public:
            // The windows of b may start anywhere from first to last.
            WindowSearch(std::span<const double> a, std::int64_t a_start, std::span<const double> b,
                         std::int64_t first, std::int64_t last, std::int64_t length)
                : first_(first), window_(copy(a, a_start, length)), region_(copy(b, first, last - first + length)),
                  energy_(region_.size() + 1, 0.0) {
                for (std::size_t i = 0; i < region_.size(); ++i) {
                    energy_[i + 1] = energy_[i] + region_[i] * region_[i];
                }
                window_energy_ = dot(window_.data(), window_.data(), window_.size());
            }

            [[nodiscard]] double Score(std::int64_t b_start) const {
                const auto offset = static_cast<std::size_t>(b_start - first_);
                const double region_energy = energy_[offset + window_.size()] - energy_[offset];
                const double energy = std::sqrt(window_energy_ * std::max(0.0, region_energy));
                return energy > 0.0 ? dot(window_.data(), region_.data() + offset, window_.size()) / energy : 0.0;
            }

        private:
            static std::vector<double> copy(std::span<const double> samples, std::int64_t start, std::int64_t length) {
                std::vector<double> result(static_cast<std::size_t>(length));
                for (std::int64_t i = 0; i < length; ++i) {
                    result[static_cast<std::size_t>(i)] = at(samples, start + i);
                }
                return result;
            }

            // Separate sums let the compiler use vector instructions.
            static double dot(const double *a, const double *b, std::size_t length) {
                std::array<double, 8> sums{};
                std::size_t i = 0;
                for (; i + sums.size() <= length; i += sums.size()) {
                    for (std::size_t lane = 0; lane < sums.size(); ++lane) {
                        sums[lane] += a[i + lane] * b[i + lane];
                    }
                }
                double sum = std::accumulate(sums.begin(), sums.end(), 0.0);
                for (; i < length; ++i) {
                    sum += a[i] * b[i];
                }
                return sum;
            }

            std::int64_t first_;
            std::vector<double> window_;
            std::vector<double> region_;
            std::vector<double> energy_;
            double window_energy_ = 0.0;
        };

        // Pitch period in samples around center, or 0 when it is not voiced.
        std::int64_t pitch_period(std::span<const double> samples, std::int64_t center, int sample_rate) {
            const auto window = static_cast<std::int64_t>(kPitchWindowMs * 0.001 * sample_rate);
            const auto shortest = std::max<std::int64_t>(2, static_cast<std::int64_t>(sample_rate / kMaximumF0));
            const auto longest = static_cast<std::int64_t>(sample_rate / kMinimumF0);
            const auto span = window + longest;
            const auto size = static_cast<std::int64_t>(samples.size());
            if (size < span) {
                return 0;
            }
            const auto start = std::clamp<std::int64_t>(center - span / 2, 0, size - span);
            if (window_rms(samples, start, window) < kSilenceRms) {
                return 0;
            }

            std::vector<double> scores(static_cast<std::size_t>(longest + 1), 0.0);
            double best = 0.0;
            const WindowSearch search(samples, start, samples, start + shortest, start + longest, window);
            for (std::int64_t lag = shortest; lag <= longest; ++lag) {
                const double score = search.Score(start + lag);
                scores[static_cast<std::size_t>(lag)] = score;
                best = std::max(best, score);
            }
            if (best < kVoicedCorrelation) {
                return 0;
            }
            // The shortest peak close to the best one; longer ones are
            // multiples of the period. Start past the main lobe around lag 0.
            std::int64_t lag = shortest;
            while (lag < longest && scores[static_cast<std::size_t>(lag)] > 0.5 * best) {
                ++lag;
            }
            for (; lag < longest; ++lag) {
                const auto index = static_cast<std::size_t>(lag);
                if (scores[index] >= 0.9 * best && scores[index] >= scores[index - 1] &&
                    scores[index] >= scores[index + 1]) {
                    return lag;
                }
            }
            return 0;
        }

        // 0 to 1 with zero slope at both ends.
        double raised_cosine(double phase) {
            return 0.5 * (1.0 - std::cos(std::numbers::pi * std::clamp(phase, 0.0, 1.0)));
        }

        // Mean of the envelope over a window of the note.
        double mean_gain(const std::vector<double> &gains, std::int64_t start, std::int64_t length) {
            double sum = 0.0;
            for (std::int64_t i = 0; i < length; ++i) {
                sum += gains[static_cast<std::size_t>(
                        std::clamp<std::int64_t>(start + i, 0, static_cast<std::int64_t>(gains.size()) - 1))];
            }
            return length > 0 ? sum / static_cast<double>(length) : 0.0;
        }

    }// namespace

    std::optional<Join> PlanJoin(const JoinNote &outgoing, const JoinNote &incoming, int sample_rate) {
        if (sample_rate <= 0 || outgoing.length <= 0 || incoming.length <= 0) {
            return std::nullopt;
        }
        const auto overlap = outgoing.position + outgoing.length - incoming.position;
        // One note inside the other is not a join either.
        if (overlap <= 0 || overlap > outgoing.length || overlap > incoming.length) {
            return std::nullopt;
        }

        Join join;
        join.fade_length = overlap;

        // Sample indices of the start of the fade in both buffers.
        const auto outgoing_start = outgoing.offset + (incoming.position - outgoing.position);
        const auto incoming_start = incoming.offset;
        const auto outgoing_period = pitch_period(outgoing.samples, outgoing_start + overlap / 2, sample_rate);
        const auto incoming_period = pitch_period(incoming.samples, incoming_start + overlap / 2, sample_rate);
        const bool voiced = outgoing_period > 0 && incoming_period > 0;

        if (voiced) {
            const auto window = std::max(overlap, 2 * outgoing_period);
            const auto limit = std::min(outgoing_period, incoming_period) / 2;
            const WindowSearch search(outgoing.samples, outgoing_start, incoming.samples, incoming_start - limit,
                                      incoming_start + limit, window);
            double best = search.Score(incoming_start);
            for (std::int64_t distance = 1; distance <= limit; ++distance) {
                for (const auto shift: {-distance, distance}) {
                    const double score = search.Score(incoming_start - shift);
                    if (score > best) {
                        best = score;
                        join.shift = shift;
                    }
                }
            }
        }

        // A render may have no audio before its first sample; start the fade
        // where the shifted note begins.
        join.fade_start = std::clamp<std::int64_t>(join.shift - incoming.offset, 0, overlap - 1);
        join.fade_length = overlap - join.fade_start;
        join.similarity = std::clamp(correlation(outgoing.samples, outgoing_start + join.fade_start, incoming.samples,
                                                 incoming_start - join.shift + join.fade_start, join.fade_length),
                                     0.0, 1.0);

        if (voiced) {
            // Compare at least two periods so the level does not depend on
            // where in a period the fade falls.
            const auto window = std::max(join.fade_length, 2 * std::max(outgoing_period, incoming_period));
            const auto outgoing_gains = outgoing.envelope.WithoutEdges(false, true).GainCurve(static_cast<std::size_t>(outgoing.length), sample_rate);
            const auto incoming_gains = incoming.envelope.WithoutEdges(true, false).GainCurve(static_cast<std::size_t>(incoming.length), sample_rate);
            const double outgoing_level = window_rms(outgoing.samples, outgoing_start, window) *
                                          mean_gain(outgoing_gains, outgoing.length - overlap, overlap);
            const double incoming_level = window_rms(incoming.samples, incoming_start - join.shift, window) *
                                          mean_gain(incoming_gains, 0, overlap);
            if (outgoing_level > kSilenceRms && incoming_level > kSilenceRms) {
                join.level_db = std::clamp(20.0 * std::log10(incoming_level / outgoing_level), -kMaximumLevelStepDb,
                                           kMaximumLevelStepDb);
                // Half of each note at most, so its two glides never overlap.
                const auto glide = static_cast<std::int64_t>(kLevelGlideMs * 0.001 * sample_rate);
                join.outgoing_glide = std::min(glide, outgoing.length / 2);
                join.incoming_glide = std::min(glide, incoming.length / 2);
            }
        }
        return join;
    }

    std::vector<double> JoinedGains(const JoinNote &note, const Join *head, const Join *tail, int sample_rate) {
        auto gains = note.envelope.WithoutEdges(head != nullptr, tail != nullptr)
                             .GainCurve(static_cast<std::size_t>(std::max<std::int64_t>(0, note.length)), sample_rate);
        const auto length = static_cast<std::int64_t>(gains.size());

        // The two fades of a join sum to unit power for signals with the
        // measured correlation: an equal-gain fade for matching waveforms and
        // an equal-power fade for unrelated ones.
        const auto fade_gain = [](const Join &join, std::int64_t index, bool incoming) {
            const double rising = raised_cosine((static_cast<double>(index) + 0.5) / static_cast<double>(join.fade_length));
            const double falling = 1.0 - rising;
            const double power = rising * rising + falling * falling + 2.0 * join.similarity * rising * falling;
            return (incoming ? rising : falling) / std::sqrt(power);
        };

        if (head != nullptr) {
            const auto fade_end = head->fade_start + head->fade_length;
            for (std::int64_t i = 0; i < std::min(fade_end, length); ++i) {
                gains[static_cast<std::size_t>(i)] *= i < head->fade_start ? 0.0 : fade_gain(*head, i - head->fade_start, true);
            }
            // The full correction applies through the fade, then glides back.
            for (std::int64_t i = 0; i < std::min(fade_end + head->incoming_glide, length); ++i) {
                const double amount = i < fade_end ? 1.0
                                                   : 1.0 - raised_cosine(static_cast<double>(i - fade_end) /
                                                                         static_cast<double>(head->incoming_glide));
                gains[static_cast<std::size_t>(i)] *= std::pow(10.0, -0.5 * head->level_db * amount / 20.0);
            }
        }
        if (tail != nullptr) {
            const auto fade_begin = length - tail->fade_length;
            for (std::int64_t i = std::max<std::int64_t>(0, fade_begin); i < length; ++i) {
                gains[static_cast<std::size_t>(i)] *= fade_gain(*tail, i - fade_begin, false);
            }
            for (std::int64_t i = std::max<std::int64_t>(0, fade_begin - tail->outgoing_glide); i < length; ++i) {
                const double amount = i >= fade_begin ? 1.0
                                                      : 1.0 - raised_cosine(static_cast<double>(fade_begin - i) /
                                                                            static_cast<double>(tail->outgoing_glide));
                gains[static_cast<std::size_t>(i)] *= std::pow(10.0, 0.5 * tail->level_db * amount / 20.0);
            }
        }
        return gains;
    }

}// namespace lessampler
