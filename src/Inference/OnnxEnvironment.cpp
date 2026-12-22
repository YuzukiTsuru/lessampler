/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Inference/OnnxEnvironment.h"

#include <onnxruntime_cxx_api.h>

namespace lessampler {

    Ort::Env &OnnxEnvironment() {
        static Ort::Env environment(ORT_LOGGING_LEVEL_WARNING, "lessampler");
        return environment;
    }

    Ort::SessionOptions MakeSessionOptions(int threads) {
        Ort::SessionOptions options;
        if (threads > 0) {
            options.SetIntraOpNumThreads(threads);
        }
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        return options;
    }

}// namespace lessampler
