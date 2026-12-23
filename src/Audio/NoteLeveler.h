/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_NOTELEVELER_H
#define LESSAMPLER_AUDIO_NOTELEVELER_H

#include <span>

namespace lessampler {

    /*
     * Loudness-weighted RMS (the K-weighting of ITU-R BS.1770) over the 20 ms
     * windows within 10 dB of the loudest one, so silence does not count.
     */
    [[nodiscard]] double SustainedLevel(std::span<const double> samples, int sample_rate);

    /*
     * Even out the loudness of a rendered note, then scale it by volume.
     *
     * The gain follows the note instead of being one number: the previous
     * vowel at the head of a VCV sample and the note's own vowel, which starts
     * at sustain_start_ms, both go to a common level, and the consonant lies in
     * between. A quiet vowel therefore does not lift its consonant. Slow level
     * changes inside the vowel are reduced, hissing consonants are kept below
     * the vowels, a quiet, unsteady head that only rises is the start of a CV
     * sample and keeps its distance to the vowel, and a breath after a vowel keeps its distance to it. A note
     * without any voice only gets its peak set to 0.5 * volume. Clamps to
     * [-1, 1] and replaces non-finite samples with zero.
     */
    void LevelNote(std::span<double> samples, int sample_rate, double sustain_start_ms, double volume);

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_NOTELEVELER_H
