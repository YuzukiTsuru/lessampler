/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_ASSEMBLY_JOINPLANNER_H
#define LESSAMPLER_ASSEMBLY_JOINPLANNER_H

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Assembly/Envelope.h"

namespace lessampler {

    /*
     * One note of a join. samples is the whole mono render; the note plays
     * length samples from offset on, starting at position in the song. The
     * audio around that range is used to compare the two notes.
     */
    struct JoinNote {
        std::span<const double> samples;
        std::int64_t position = 0;
        std::int64_t offset = 0;
        std::int64_t length = 0;
        Envelope envelope;
    };

    /*
     * How two overlapping notes are joined. The fade covers
     * [incoming.position + fade_start, incoming.position + fade_start + fade_length).
     */
    struct Join {
        std::int64_t fade_start = 0;
        std::int64_t fade_length = 0;
        // Delay of the incoming waveform in samples, for phase alignment. The
        // note keeps its position; only the audio inside it moves.
        std::int64_t shift = 0;
        // Correlation of the two notes across the fade, 0 to 1.
        double similarity = 0.0;
        // Level of the incoming note relative to the outgoing one, already
        // limited. Half of it is applied to each side.
        double level_db = 0.0;
        // Length of the level glide on each side.
        std::int64_t outgoing_glide = 0;
        std::int64_t incoming_glide = 0;
    };

    /*
     * Plan the join of two notes from their audio. Returns nullopt when they
     * do not overlap, which leaves a deliberate gap alone.
     */
    [[nodiscard]] std::optional<Join> PlanJoin(const JoinNote &outgoing, const JoinNote &incoming, int sample_rate);

    /*
     * Gain per sample of a note. head joins it to the previous note and tail to
     * the next one; a null edge keeps the UST envelope.
     */
    [[nodiscard]] std::vector<double> JoinedGains(const JoinNote &note, const Join *head, const Join *tail,
                                                  int sample_rate);

}// namespace lessampler

#endif//LESSAMPLER_ASSEMBLY_JOINPLANNER_H
