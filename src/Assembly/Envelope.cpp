/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Assembly/Envelope.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>
#include <system_error>
#include <vector>

#include "Core/Error.h"
#include "Core/Text.h"

namespace lessampler {

    namespace {

        struct Point {
            double x = 0.0;
            double gain = 0.0;
        };

        double parse_value(std::string_view text, double fallback) {
            text = Trim(text);
            if (text.empty()) {
                return fallback;
            }
            double value{};
            const auto *begin = text.data();
            const auto *end = begin + text.size();
            const auto result = std::from_chars(begin, end, value);
            if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value)) {
                return fallback;
            }
            return value;
        }

        std::vector<std::string_view> split(std::string_view text) {
            std::vector<std::string_view> fields;
            while (true) {
                const auto comma = text.find(',');
                if (comma == std::string_view::npos) {
                    fields.push_back(text);
                    break;
                }
                fields.push_back(text.substr(0, comma));
                text.remove_prefix(comma + 1);
            }
            return fields;
        }

        double clamp_volume(double value) {
            return std::clamp(value, 0.0, 200.0);
        }

    }// namespace

    Envelope Envelope::Default() {
        return Envelope{};
    }

    Envelope Envelope::Parse(std::string_view text) {
        Envelope envelope = Default();
        text = Trim(text);
        if (text.empty()) {
            return envelope;
        }

        const auto fields = split(text);

        const auto field_value = [&fields](std::size_t index, double fallback) {
            if (index >= fields.size()) {
                return fallback;
            }
            const auto field = Trim(fields[index]);
            if (field.empty()) {
                return 0.0;
            }
            return parse_value(field, fallback);
        };

        envelope.p1 = field_value(0, envelope.p1);
        envelope.p2 = field_value(1, envelope.p2);
        envelope.p3 = field_value(2, envelope.p3);
        envelope.v1 = field_value(3, envelope.v1);
        envelope.v2 = field_value(4, envelope.v2);
        envelope.v3 = field_value(5, envelope.v3);
        envelope.v4 = field_value(6, envelope.v4);

        // Optional release section: [%], p4, p5, v5. A bare numeric first
        // element is accepted too, for hosts that omit the % placeholder.
        std::size_t index = 7;
        if (index < fields.size() && Trim(fields[index]) == "%") {
            ++index;
        }
        envelope.p4 = field_value(index, envelope.p4);
        envelope.p5 = field_value(index + 1, envelope.p5);
        envelope.v5 = field_value(index + 2, envelope.v5);

        envelope.p1 = std::max(0.0, envelope.p1);
        envelope.p2 = std::max(0.0, envelope.p2);
        envelope.p3 = std::max(0.0, envelope.p3);
        envelope.p4 = std::max(0.0, envelope.p4);
        envelope.p5 = std::max(0.0, envelope.p5);
        envelope.v1 = clamp_volume(envelope.v1);
        envelope.v2 = clamp_volume(envelope.v2);
        envelope.v3 = clamp_volume(envelope.v3);
        envelope.v4 = clamp_volume(envelope.v4);
        envelope.v5 = clamp_volume(envelope.v5);

        return envelope;
    }

    Envelope Envelope::WithoutEdges(bool attack, bool release) const {
        Envelope result = *this;
        if (attack) {
            result.hold_head = true;
            result.p1 = 0.0;
            result.p2 = 0.0;
            result.v1 = v2;
        }
        if (release) {
            result.hold_tail = true;
            result.p3 = 0.0;
            result.p4 = 0.0;
            result.v4 = v3;
        }
        return result;
    }

    std::vector<double> Envelope::GainCurve(std::size_t sample_count, int sample_rate) const {
        if (sample_count == 0) {
            return {};
        }
        if (sample_rate <= 0) {
            throw parameter_error("Envelope sample rate must be positive");
        }

        const double length_ms = static_cast<double>(sample_count) * 1000.0 / static_cast<double>(sample_rate);

        // A short note can be shorter than the envelope's own attack and
        // release. Scale the time constants instead of collapsing the points,
        // which otherwise leaves the note at full gain until it is cut.
        double envelope_p1 = p1;
        double envelope_p2 = p2;
        double envelope_p3 = p3;
        double envelope_p4 = p4;
        double envelope_p5 = p5;
        const double envelope_total = envelope_p1 + envelope_p2 + envelope_p3 + envelope_p4 + envelope_p5;
        if (envelope_total > length_ms && envelope_total > 0.0) {
            const double scale = length_ms / envelope_total;
            envelope_p1 *= scale;
            envelope_p2 *= scale;
            envelope_p3 *= scale;
            envelope_p4 *= scale;
            envelope_p5 *= scale;
        }

        std::vector<Point> points;
        points.reserve(7);
        points.push_back(Point{0.0, hold_head ? v1 / 100.0 : 0.0});
        points.push_back(Point{envelope_p1, v1 / 100.0});
        points.push_back(Point{envelope_p1 + envelope_p2, v2 / 100.0});
        points.push_back(Point{envelope_p1 + envelope_p2 + envelope_p5, v5 / 100.0});
        points.push_back(Point{length_ms - envelope_p4 - envelope_p3, v3 / 100.0});
        points.push_back(Point{length_ms - envelope_p4, v4 / 100.0});
        points.push_back(Point{length_ms, hold_tail ? v4 / 100.0 : 0.0});

        for (auto &point: points) {
            point.x = std::clamp(point.x, 0.0, length_ms);
        }
        for (std::size_t i = 1; i < points.size(); ++i) {
            points[i].x = std::max(points[i].x, points[i - 1].x);
        }

        std::vector<double> gains(sample_count);
        std::size_t segment = 0;
        for (std::size_t i = 0; i < sample_count; ++i) {
            const double time_ms = static_cast<double>(i) * 1000.0 / static_cast<double>(sample_rate);
            while (segment + 1 < points.size() && time_ms > points[segment + 1].x) {
                ++segment;
            }

            const Point &left = points[segment];
            const Point &right = points[std::min(segment + 1, points.size() - 1)];
            if (right.x <= left.x) {
                gains[i] = right.gain;
            } else {
                const double fraction = std::clamp((time_ms - left.x) / (right.x - left.x), 0.0, 1.0);
                gains[i] = left.gain + (right.gain - left.gain) * fraction;
            }
        }

        return gains;
    }

}// namespace lessampler
