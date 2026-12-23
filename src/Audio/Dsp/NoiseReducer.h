/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_AUDIO_DSP_NOISEREDUCER_H
#define LESSAMPLER_AUDIO_DSP_NOISEREDUCER_H

#include <span>
#include <vector>

namespace lessampler {

    /*
     * Remove steady background noise (hiss, hum) from a voicebank sample
     * before it is analyzed.
     *
     * The noise spectrum comes from the quietest frames of the sample, the
     * gain is the log-spectral amplitude estimator of Ephraim and Malah with a
     * decision-directed SNR. The strength follows the measured noise floor: a
     * sample more than 40 dB above its noise is returned unchanged, and so is
     * one without 0.3 s of steady noise to measure: its quietest frames are a
     * consonant or the end of a vowel.
     */
    [[nodiscard]] std::vector<double> ReduceNoise(std::span<const double> samples, int sample_rate);

}// namespace lessampler

#endif//LESSAMPLER_AUDIO_DSP_NOISEREDUCER_H
