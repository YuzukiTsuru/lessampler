/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_ASSEMBLY_PHRASEDYNAMICS_H
#define LESSAMPLER_ASSEMBLY_PHRASEDYNAMICS_H

#include <span>
#include <vector>

#include "Assembly/Timeline.h"
#include "Audio/AudioBuffer.h"

namespace lessampler {

    /*
     * The loudness a singer gives a song that the notes do not write down:
     * high notes are louder, a phrase rises and relaxes towards its end, and a
     * long note swells and fades. Louder is also brighter, as in a real voice.
     * Only notes with a pitch take part; breaths between them stay as they are.
     */
    class PhraseDynamics {
    public:
        static constexpr double hop_ms = 5.0;

        // Gain in dB every hop_ms from the start of the song. The mean over the
        // sung time is zero. Empty when no note has a pitch.
        [[nodiscard]] static std::vector<double> Curve(std::span<const TimelineNote> notes);

        // Applies amount (0 to 1) of the curve in place.
        static void Process(std::span<double> interleaved, int sample_rate, int channels,
                            std::span<const TimelineNote> notes, double amount);
    };

}// namespace lessampler

#endif//LESSAMPLER_ASSEMBLY_PHRASEDYNAMICS_H
