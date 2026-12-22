/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_NEURAL_NEURALFEATURES_H
#define LESSAMPLER_SYNTHESIS_NEURAL_NEURALFEATURES_H

#include <cstddef>
#include <span>
#include <vector>

#include "Config/NeuralVocoderSpec.h"
#include "Pitch/F0Estimator.h"

namespace lessampler {

    /*
     * A segment whose loudest log-mel bin stays below this is silence. The
     * value is NHVSing's -9.2 (natural log), converted to the spec's log base.
     */
    [[nodiscard]] float MelSilenceThreshold(const NeuralVocoderSpec &spec);

    /*
     * Zero-pad to a whole number of hops. The mel front end drops a trailing
     * partial hop, which would leave up to hop_size - 1 samples of silence at
     * the end of the vocoder output.
     */
    [[nodiscard]] std::vector<double> PadToHop(std::span<const double> samples, int hop_size);

    /*
     * Resample an F0 track onto mel-frame times and fill unvoiced stretches
     * with interpolated F0. uv is 0 for voiced frames and 1 for unvoiced.
     * Voiced and unvoiced neighbours are never blended: the nearest one wins.
     * The frame time and F0 clamp come from the vocoder spec.
     */
    void BuildMelF0Track(const F0Track &track, std::size_t frames, std::vector<float> &f0,
                         std::vector<float> &uv, const NeuralVocoderSpec &spec);

    /*
     * Fill leading/trailing unvoiced F0 and interpolate internal gaps in place.
     * uv keeps its original values (0 voiced, non-zero unvoiced).
     */
    void FillUnvoicedF0(std::vector<float> &f0, std::span<const float> uv, std::size_t frames);

    /*
     * Split a time-major log-mel into pieces of shortest to longest frames,
     * each ending at the quietest moment in reach. Returns the borders, from 0
     * to the number of frames; only the last piece may be shorter.
     */
    [[nodiscard]] std::vector<std::size_t> QuietCuts(std::span<const float> mel, std::size_t bins,
                                                     std::size_t shortest, std::size_t longest);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_NEURAL_NEURALFEATURES_H
