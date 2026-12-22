/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_ASSEMBLY_MIXER_H
#define LESSAMPLER_ASSEMBLY_MIXER_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

#include "Assembly/Envelope.h"
#include "Assembly/Timeline.h"
#include "Audio/AudioBuffer.h"

namespace lessampler {

    struct MixSegment {
        std::filesystem::path input;
        double skip_ms = 0.0;
        double length_ms = 0.0;
        Envelope envelope;
        /*
         * Raised-cosine fade at the true head and tail of the placed segment.
         * It is independent of the UST envelope and only removes the edge
         * discontinuity from a resampler buffer. Set to zero for bit-exact
         * assembly tests.
         */
        double declick_ms = 1.0;
    };

    class Mixer {
    public:
        /*
     * Read an existing output file, or create an empty buffer with the given
     * fallback layout. A zero-byte file is treated as an empty output.
     */
        [[nodiscard]] static InterleavedBuffer LoadOrCreate(const std::filesystem::path &output, int fallback_rate, int fallback_channels);

        /*
     * Append a segment at an absolute position. position_samples may be
     * negative; the leading part of the segment is then dropped.
     */
        static void AppendAt(InterleavedBuffer &output, const MixSegment &segment, std::int64_t position_samples);

        /*
     * Classic wavtool placement: the segment starts overlap_ms before the
     * current end of the output. A negative overlap inserts silence.
     */
        static void AppendRelative(InterleavedBuffer &output, const MixSegment &segment, double overlap_ms);

        /*
     * Mix a whole song. Each connected note is crossfaded with the one before
     * it, phase-aligned, and matched in level (see JoinPlanner). Notes
     * next to a rest keep their full envelope, as AppendAt renders them.
     */
        static void AppendJoined(InterleavedBuffer &output, std::span<const TimelineNote> notes);

        /*
     * Clamp to [-1, 1] and write 16-bit PCM. When peak_limit is > 0 and the
     * mixed peak exceeds it, the whole buffer is scaled down first.
     */
        static void Write(const InterleavedBuffer &output, const std::filesystem::path &path, double peak_limit = 0.0);
    };

}// namespace lessampler

#endif//LESSAMPLER_ASSEMBLY_MIXER_H
