/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_HOST_RESAMPLER_PITCHBENDDECODER_H
#define LESSAMPLER_HOST_RESAMPLER_PITCHBENDDECODER_H

#include <string_view>
#include <vector>

namespace lessampler {

    class PitchBendDecoder {
    public:
        PitchBendDecoder(std::string_view pitch, int count);

        [[nodiscard]] std::vector<int> GetPitchBend() const;

    private:
        std::string_view pitch;
        std::vector<int> pitch_bend;

    private:
        static int GetDataFromUTAU64(char value);

        void PitchBendDecode();
    };

}// namespace lessampler

#endif//LESSAMPLER_HOST_RESAMPLER_PITCHBENDDECODER_H
