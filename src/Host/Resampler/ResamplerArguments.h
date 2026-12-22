/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_HOST_RESAMPLER_RESAMPLERARGUMENTS_H
#define LESSAMPLER_HOST_RESAMPLER_RESAMPLERARGUMENTS_H

#include <string>

namespace lessampler {

    /*
     * The UTAU resampler command line, converted to numbers but not yet
     * checked against the sample. Times are in milliseconds.
     */
    struct ResamplerArguments {
        std::string input_file_name;
        std::string output_file_name;
        double target_f0 = 0.0;
        // Consonant speed: 2^(time_percent / 100 - 1).
        double velocity = 1.0;
        std::string flags;
        double offset = 0.0;
        double required_length = 0.0;
        double fixed_length = 0.0;
        // Unused tail. Negative counts from the offset instead of the end.
        double cutoff = 0.0;
        double volume = 1.0;
        int modulation = 0;
        int tempo = 120;
        bool has_pitch_bend = false;
        std::string pitch_bend;
    };

}// namespace lessampler

#endif//LESSAMPLER_HOST_RESAMPLER_RESAMPLERARGUMENTS_H
