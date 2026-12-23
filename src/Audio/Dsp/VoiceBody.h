/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_DSP_VOICEBODY_H
#define LESSAMPLER_AUDIO_DSP_VOICEBODY_H

#include <span>

namespace lessampler {

    /*
     * Gives a thin voice more body.
     *
     * Thinness is measured on the loud parts of the whole song as the alpha
     * ratio: the energy from 1 to 5 kHz over the energy from 50 Hz to 1 kHz,
     * in dB. A low shelf then lifts the low harmonics by just as much as the
     * ratio needs to come down to target_db, at most max_gain_db. One gain
     * for the song keeps the differences between vowels, and a voice that is
     * full enough is not changed.
     */
    class VoiceBody {
    public:
        // The shelf gain in dB that the song needs, 0 when it is full enough.
        [[nodiscard]] static double Shortfall(std::span<const double> interleaved, int sample_rate, int channels,
                                              double target_db, double max_gain_db);

        // Applies the shelf in place and returns its gain in dB.
        static double Process(std::span<double> interleaved, int sample_rate, int channels, double target_db,
                              double max_gain_db);
    };

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_DSP_VOICEBODY_H
