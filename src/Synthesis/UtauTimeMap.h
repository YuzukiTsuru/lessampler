/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_UTAUTIMEMAP_H
#define LESSAMPLER_SYNTHESIS_UTAUTIMEMAP_H

#include <cstddef>
#include <span>

#include "Synthesis/NoteParams.h"

namespace lessampler {

    /*
     * The UTAU time and pitch controls, shared by every backend: the fixed
     * part plays at the consonant velocity, the rest is stretched to fill the
     * note, and the pitch bend is a piecewise-linear curve.
     */
    [[nodiscard]] double SourceTimeMs(const NoteParams &params, double output_ms);

    // Pitch bend in cents. Out-of-range times hold the nearest value.
    [[nodiscard]] double PitchBendCents(const NoteParams &params, double output_ms, int sample_rate);

    // Interpolation point between two frames of a track.
    struct FramePosition {
        std::size_t left = 0;
        std::size_t right = 0;
        double fraction = 0.0;
    };

    // frame_count must be positive.
    [[nodiscard]] FramePosition LocateFrame(double time_ms, double frame_period_ms, std::size_t frame_count);

    /*
     * Mean voiced F0, weighted toward steady regions so onsets and octave
     * errors count less. Zero when nothing lies in 55-1200 Hz.
     */
    [[nodiscard]] double SteadyMeanF0(std::span<const double> f0);

    /*
     * Scale a contour so its steady mean lands on target_f0. The shape is
     * kept: modulation is applied once, later, per output frame.
     */
    void CenterF0(std::span<double> f0, double target_f0);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_UTAUTIMEMAP_H
