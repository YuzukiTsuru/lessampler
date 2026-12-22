/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_NEURAL_NEURALFRONTEND_H
#define LESSAMPLER_SYNTHESIS_NEURAL_NEURALFRONTEND_H

#include <cstddef>
#include <vector>

#include "Audio/SampleSource.h"
#include "Config/Config.h"
#include "Synthesis/NoteParams.h"
#include "Synthesis/World/WorldModel.h"

namespace lessampler {

    // Vocoder input for one note. mel is time-major.
    struct NeuralFeatures {
        std::vector<float> mel;
        std::vector<float> f0;
        std::vector<float> uv;
        std::size_t frames = 0;
    };

    /*
     * Note-independent input of the configured frontend. samples is filled
     * only for source-wave and mel only for source-mel.
     */
    struct NeuralSource {
        NeuralFrontendKind frontend = NeuralFrontendKind::world;
        NeuralVocoderSpec spec;
        double target_rms = 0.0;
        double mel_hop_ms = 0.0;
        std::size_t mel_frames = 0;
        std::vector<float> mel;
        std::vector<double> samples;
    };

    [[nodiscard]] NeuralSource PrepareNeuralSource(const SampleSource &sample, const Config &configure);

    /*
     * Features of one note.
     *
     * world           render with WORLD, then extract the mel (recommended)
     * world-spectral  mel from the transformed WORLD envelope, no waveform
     * source-mel      warp the sample's own mel through the UTAU time map
     * source-wave     warp the sample's waveform, then extract the mel
     */
    [[nodiscard]] NeuralFeatures BuildNeuralFeatures(const NeuralSource &source, const WorldModel &model,
                                                     const NoteParams &params);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_NEURAL_NEURALFRONTEND_H
