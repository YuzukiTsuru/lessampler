/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Assembly/PhraseDynamics.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace lessampler {

    namespace {

        // Between the 3 dB per octave of the KTH performance rules and the
        // 8 to 9 dB measured on singers (Titze and Sundberg 1992).
        constexpr double db_per_semitone = 0.4;
        constexpr double max_pitch_db = 3.5;
        // Low notes give way less: the ear hears them softer already.
        constexpr double low_db_per_semitone = 0.15;
        constexpr double min_pitch_db = -1.5;

        constexpr double phrase_gap_ms = 120.0;
        constexpr double min_phrase_ms = 1500.0;
        constexpr double phrase_peak = 0.55;
        constexpr double phrase_start_db = -1.5;
        constexpr double phrase_end_db = -2.5;

        constexpr double long_note_ms = 400.0;
        constexpr double swell_db = 1.0;
        constexpr double fade_db = -1.5;

        // Notes blend into each other instead of stepping.
        constexpr double smooth_ms = 60.0;

        // The voice above this gains extra level with loudness.
        constexpr double bright_hz = 1500.0;
        constexpr double bright_db_per_db = 0.4;

        struct Sung {
            double start = 0.0;
            double end = 0.0;
            double pitch = 0.0;
        };

        // 0 at the peak, 1 at either end of the phrase.
        double phrase_db(double position) {
            const double side = position < phrase_peak ? (phrase_peak - position) / phrase_peak
                                                       : (position - phrase_peak) / (1.0 - phrase_peak);
            return side * side * (position < phrase_peak ? phrase_start_db : phrase_end_db);
        }

        // Up to the swell at 40 % of the note, then down to the fade.
        double long_note_db(double position) {
            constexpr double top = 0.4;
            if (position < top) {
                return swell_db * std::sin(0.5 * std::numbers::pi * position / top);
            }
            const double fall = 0.5 - 0.5 * std::cos(std::numbers::pi * (position - top) / (1.0 - top));
            return swell_db + (fade_db - swell_db) * fall;
        }

        // Median pitch, every note counted by its length.
        double middle_pitch(std::vector<Sung> notes) {
            std::ranges::sort(notes, {}, &Sung::pitch);
            double total = 0.0;
            for (const auto &note: notes) {
                total += note.end - note.start;
            }
            double sum = 0.0;
            for (const auto &note: notes) {
                sum += note.end - note.start;
                if (sum >= 0.5 * total) {
                    return note.pitch;
                }
            }
            return notes.back().pitch;
        }

        std::vector<double> smooth(const std::vector<double> &curve) {
            const int radius = static_cast<int>(smooth_ms / PhraseDynamics::hop_ms);
            const int last = static_cast<int>(curve.size()) - 1;
            std::vector<double> result(curve.size());
            for (int i = 0; i <= last; ++i) {
                double sum = 0.0;
                double weights = 0.0;
                for (int k = -radius; k <= radius; ++k) {
                    const double weight = 1.0 + std::cos(std::numbers::pi * k / (radius + 1.0));
                    sum += weight * curve[static_cast<std::size_t>(std::clamp(i + k, 0, last))];
                    weights += weight;
                }
                result[static_cast<std::size_t>(i)] = sum / weights;
            }
            return result;
        }

    }// namespace

    std::vector<double> PhraseDynamics::Curve(std::span<const TimelineNote> notes) {
        std::vector<Sung> sung;
        for (const auto &note: notes) {
            const double end = note.position_ms + note.length_ms;
            if (note.pitch && std::isfinite(*note.pitch) && note.length_ms > 0.0 && end > 0.0) {
                sung.push_back({std::max(0.0, note.position_ms), end, *note.pitch});
            }
        }
        if (sung.empty()) {
            return {};
        }
        std::ranges::stable_sort(sung, {}, &Sung::start);
        const double middle = middle_pitch(sung);
        double song_end = 0.0;
        for (const auto &note: sung) {
            song_end = std::max(song_end, note.end);
        }

        std::vector<double> curve(static_cast<std::size_t>(song_end / hop_ms) + 2, 0.0);
        std::vector<bool> voiced(curve.size(), false);
        double held = 0.0;
        std::size_t filled = 0;
        for (std::size_t first = 0; first < sung.size();) {
            std::size_t next = first + 1;
            double phrase_end = sung[first].end;
            while (next < sung.size() && sung[next].start - phrase_end < phrase_gap_ms) {
                phrase_end = std::max(phrase_end, sung[next].end);
                ++next;
            }
            const double phrase_start = sung[first].start;
            const double phrase_ms = phrase_end - phrase_start;
            for (std::size_t index = first; index < next; ++index) {
                const auto &note = sung[index];
                const double level = note.pitch >= middle
                                             ? std::min(db_per_semitone * (note.pitch - middle), max_pitch_db)
                                             : std::max(low_db_per_semitone * (note.pitch - middle), min_pitch_db);
                const double end = index + 1 < next ? std::max(note.start, sung[index + 1].start) : phrase_end;
                const auto from = static_cast<std::size_t>(note.start / hop_ms);
                const auto to = std::min(static_cast<std::size_t>(end / hop_ms) + 1, curve.size());
                for (std::size_t frame = from; frame < to; ++frame) {
                    const double time = static_cast<double>(frame) * hop_ms;
                    double value = level;
                    if (phrase_ms >= min_phrase_ms) {
                        value += phrase_db(std::clamp((time - phrase_start) / phrase_ms, 0.0, 1.0));
                    }
                    if (end - note.start >= long_note_ms) {
                        value += long_note_db(std::clamp((time - note.start) / (end - note.start), 0.0, 1.0));
                    }
                    // Glide over the rest before a phrase.
                    if (frame == from && !voiced[frame] && frame > filled) {
                        const auto gap = static_cast<double>(frame - filled);
                        const double begin = filled == 0 ? value : held;
                        for (std::size_t rest = filled; rest < frame; ++rest) {
                            curve[rest] = begin + (value - begin) * static_cast<double>(rest - filled) / gap;
                        }
                    }
                    curve[frame] = value;
                    voiced[frame] = true;
                    held = value;
                    filled = frame + 1;
                }
            }
            first = next;
        }
        std::fill(curve.begin() + static_cast<std::ptrdiff_t>(std::min(filled, curve.size())), curve.end(), held);

        curve = smooth(curve);
        double sum = 0.0;
        double count = 0.0;
        for (std::size_t frame = 0; frame < curve.size(); ++frame) {
            if (voiced[frame]) {
                sum += curve[frame];
                count += 1.0;
            }
        }
        for (double &value: curve) {
            value -= sum / std::max(1.0, count);
        }
        return curve;
    }

    void PhraseDynamics::Process(std::span<double> interleaved, int sample_rate, int channels,
                                 std::span<const TimelineNote> notes, double amount) {
        if (interleaved.empty() || sample_rate <= 0 || channels <= 0 || amount <= 0.0) {
            return;
        }
        const auto curve = Curve(notes);
        if (curve.empty()) {
            return;
        }
        const double scale = std::min(1.0, amount);
        const auto channel_count = static_cast<std::size_t>(channels);
        const double step = 1000.0 / (static_cast<double>(sample_rate) * hop_ms);
        const double coefficient = 1.0 - std::exp(-2.0 * std::numbers::pi * bright_hz / sample_rate);
        std::vector<double> low(channel_count, 0.0);
        const std::size_t frames = interleaved.size() / channel_count;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double position = std::min(static_cast<double>(frame) * step, static_cast<double>(curve.size() - 1));
            const std::size_t left = std::min(static_cast<std::size_t>(position), curve.size() - 2);
            const double fraction = position - static_cast<double>(left);
            const double db = scale * (curve[left] * (1.0 - fraction) + curve[left + 1] * fraction);
            const double gain = std::pow(10.0, db / 20.0);
            const double bright = std::pow(10.0, bright_db_per_db * db / 20.0);
            for (std::size_t channel = 0; channel < channel_count; ++channel) {
                double &value = interleaved[frame * channel_count + channel];
                low[channel] += coefficient * (value - low[channel]);
                value = gain * (low[channel] + bright * (value - low[channel]));
            }
        }
    }

}// namespace lessampler
