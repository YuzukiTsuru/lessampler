/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_INFERENCE_ONNXENVIRONMENT_H
#define LESSAMPLER_INFERENCE_ONNXENVIRONMENT_H

namespace Ort {
    struct Env;
    struct SessionOptions;
}// namespace Ort

namespace lessampler {

    /*
     * Process-wide ONNX Runtime environment shared by the neural vocoder and
     * the RMVPE F0 estimator.
     */
    [[nodiscard]] Ort::Env &OnnxEnvironment();

    // Fully optimized CPU session; zero threads lets ONNX Runtime choose.
    [[nodiscard]] Ort::SessionOptions MakeSessionOptions(int threads);

}// namespace lessampler

#endif//LESSAMPLER_INFERENCE_ONNXENVIRONMENT_H
