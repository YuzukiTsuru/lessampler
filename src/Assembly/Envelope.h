/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_ASSEMBLY_ENVELOPE_H
#define LESSAMPLER_ASSEMBLY_ENVELOPE_H

#include <cstddef>
#include <string_view>
#include <vector>

namespace lessampler {

    /*
 * UTAU note envelope.
 *
 * The UST representation is p1,p2,p3,v1,v2,v3,v4[,%,p4,p5,v5]. The % token is
 * the overlap placeholder used by the wavtool argument list; it does not
 * participate in the gain curve. Missing trailing fields use the UTAU
 * defaults. Positions are milliseconds; volumes are percentages (0..200).
 */
    class Envelope {
    public:
        inline static constexpr std::string_view kDefault = "0,5,35,0,100,100,0,%,0,10,100";

        [[nodiscard]] static Envelope Default();

        /*
     * Parse a UST-style envelope string. Malformed numeric fields are treated
     * as zero and the result is always usable.
     */
        [[nodiscard]] static Envelope Parse(std::string_view text);

        /*
     * Piecewise-linear gain over a segment of sample_count samples.
     * The first point is relative to the start of the processed segment.
     * Gains are normalized (100% -> 1.0).
     */
        [[nodiscard]] std::vector<double> GainCurve(std::size_t sample_count, int sample_rate) const;

        /*
         * The same envelope without its attack or release: the level at the end
         * of the attack (v2) or the start of the release (v3) is held to the
         * edge. Used where a crossfade with the neighbouring note replaces them.
         */
        [[nodiscard]] Envelope WithoutEdges(bool attack, bool release) const;

        // Start and end at the first and last level instead of silence.
        bool hold_head = false;
        bool hold_tail = false;

        double p1 = 0.0;
        double p2 = 5.0;
        double p3 = 35.0;
        double p4 = 0.0;
        double p5 = 10.0;
        double v1 = 0.0;
        double v2 = 100.0;
        double v3 = 100.0;
        double v4 = 0.0;
        double v5 = 100.0;
    };

}// namespace lessampler

#endif//LESSAMPLER_ASSEMBLY_ENVELOPE_H
