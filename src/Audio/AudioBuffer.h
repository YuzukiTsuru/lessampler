/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_AUDIOBUFFER_H
#define LESSAMPLER_AUDIO_AUDIOBUFFER_H

#include <cstddef>
#include <vector>

namespace lessampler {

    // Mono audio.
    struct AudioBuffer {
        std::vector<double> samples;
        int sample_rate = 0;
    };

    /*
     * Interleaved multi-channel audio. Values are not clamped until they are
     * written, so a mix keeps its full precision.
     */
    struct InterleavedBuffer {
        std::vector<double> samples;
        int sample_rate = 0;
        int channels = 0;

        [[nodiscard]] std::size_t frames() const {
            return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0;
        }

        void resize_frames(std::size_t count) {
            samples.resize(count * static_cast<std::size_t>(channels), 0.0);
        }
    };

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_AUDIOBUFFER_H
