/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/SongRenderer.h"

#include "Core/Error.h"

#if defined(LESSAMPLER_ENABLE_NEURAL)
#include "Synthesis/Neural/FeatureAssembler.h"
#include "Synthesis/Neural/NeuralPolisher.h"
#endif

namespace lessampler {

#if defined(LESSAMPLER_ENABLE_NEURAL)

    bool SongRendererAvailable() noexcept {
        return true;
    }

    AudioBuffer PolishSong(std::span<const double> samples, int sample_rate, const Config &configure) {
        return PolishWithNeural(samples, sample_rate, configure);
    }

    AudioBuffer RenderTimeline(std::span<const TimelineNote> notes, int sample_rate, double peak_limit, bool smooth_joins,
                               const Config &configure) {
        return AssembleNeuralTimeline(notes, sample_rate, peak_limit, smooth_joins, configure);
    }

#else

    bool SongRendererAvailable() noexcept {
        return false;
    }

    AudioBuffer PolishSong(std::span<const double>, int, const Config &) {
        throw parameter_error("The neural backend is not enabled in this build");
    }

    AudioBuffer RenderTimeline(std::span<const TimelineNote>, int, double, bool, const Config &) {
        throw parameter_error("The neural backend is not enabled in this build");
    }

#endif

}// namespace lessampler
