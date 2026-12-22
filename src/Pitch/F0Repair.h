/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_PITCH_F0REPAIR_H
#define LESSAMPLER_PITCH_F0REPAIR_H

#include <span>

#include "Pitch/F0Track.h"

namespace lessampler {

    /*
     * Correct the usual tracking errors in a voicebank sample, which is sung
     * near one pitch: octave jumps, other short jumps, voicing gaps of a few
     * frames inside a voiced part, and noise or mains hum taken for voice. Every
     * one of them is audible, because WORLD and LLSM fit the envelope to the
     * F0. A track without a clear common pitch keeps its values.
     */
    void RepairF0Track(F0Track &track);

    /*
     * Remove the voicing of breaths. Trackers carry the pitch of a vowel on
     * into the breath after it, which then buzzes. Frames count as breath when
     * the waveform does not repeat at the tracked period, not even below 1 kHz,
     * and is well below the voice around it. Voiced consonants still repeat.
     */
    void UnvoiceBreaths(F0Track &track, std::span<const double> samples, int sample_rate);

}// namespace lessampler

#endif//LESSAMPLER_PITCH_F0REPAIR_H
