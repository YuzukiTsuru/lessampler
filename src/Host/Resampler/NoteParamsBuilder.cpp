/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Host/Resampler/NoteParamsBuilder.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Core/Error.h"
#include "Host/Resampler/PitchBendDecoder.h"

namespace lessampler {

    namespace {

        //  offset   fixed    stretch    cutoff
        // |--------|--------|---------|---------| sample
        //          |        |          |
        //          | base   |          |
        //          |--------|----------|          output
        //
        // base = fixed / velocity; the rest of required_length is filled by
        // the stretch region.
        void fit_to_sample(NoteParams &params, double cutoff, const AudioInfo &audio) {
            if (audio.fs <= 0) {
                throw parameter_error("The audio sample rate is invalid");
            }
            const double sample_length = static_cast<double>(audio.x_length) / static_cast<double>(audio.fs) * 1000.0;
            if (!(sample_length > 0.0)) {
                throw parameter_error("The input audio is empty");
            }

            if (!(params.velocity > 0.0)) {
                params.velocity = 1.0;
            }
            params.offset = std::max(0.0, params.offset);
            if (cutoff < 0.0) {
                cutoff = std::max(0.0, sample_length - params.offset + cutoff);
            }

            if (params.offset + cutoff >= sample_length) {
                throw parameter_error("The audio offset and whitespace exceed the audio length");
            }
            if (params.offset + cutoff + params.fixed_length >= sample_length) {
                params.fixed_length = sample_length - params.offset - cutoff;
            }
            params.fixed_length = std::max(0.0, params.fixed_length);

            const double stretch_source = sample_length - params.offset - params.fixed_length - cutoff;
            params.base_length = params.fixed_length / params.velocity;
            const double stretch_output = params.required_length - params.base_length;

            if (stretch_source <= 0.0 && stretch_output > 0.0) {
                throw parameter_error("The input audio is too short for the requested stretch");
            }
            if (stretch_output <= 0.0) {
                if (stretch_source > 0.0) {
                    throw parameter_error("The required length is shorter than the fixed part");
                }
                params.stretch_ratio = 1.0;
            } else {
                params.stretch_ratio = std::clamp(stretch_source / stretch_output, 0.0, 1.0);
            }

            const double output_samples = params.required_length * 0.001 * static_cast<double>(audio.fs) + 1.0;
            if (output_samples <= 0.0 || output_samples > static_cast<double>(std::numeric_limits<int>::max())) {
                throw parameter_error("The requested output length is invalid");
            }
            params.output_samples = static_cast<int>(output_samples);
        }

        void decode_pitch(NoteParams &params, const ResamplerArguments &arguments, const AudioInfo &audio) {
            // UTAU sends one pitch value per 1/96 of a quarter note.
            params.pitch_step = static_cast<int>(std::lround(60.0 / 96.0 / arguments.tempo * audio.fs));
            if (params.pitch_step <= 0) {
                throw parameter_error("Invalid pitch step");
            }
            const int count = params.output_samples / params.pitch_step + 2;
            params.pitch_bend = DecodePitchBend(arguments.has_pitch_bend ? arguments.pitch_bend : "", count);
        }

    }// namespace

    NoteParams BuildNoteParams(const ResamplerArguments &arguments, const AudioInfo &audio) {
        NoteParams params;
        params.output_file_name = arguments.output_file_name;
        params.target_f0 = arguments.target_f0;
        params.velocity = arguments.velocity;
        params.offset = arguments.offset;
        params.required_length = arguments.required_length;
        params.fixed_length = arguments.fixed_length;
        params.volume = arguments.volume;
        params.modulation = arguments.modulation;
        ParseVoiceStyleFlags(arguments.flags, params.style);
        fit_to_sample(params, arguments.cutoff, audio);
        decode_pitch(params, arguments, audio);
        params.required_frame = static_cast<int>(1000.0 * params.output_samples / audio.fs / audio.frame_period) + 1;
        return params;
    }

}// namespace lessampler
