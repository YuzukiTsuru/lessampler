/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_SYNTHESIS_SONGRENDERER_H
#define LESSAMPLER_SYNTHESIS_SONGRENDERER_H

#include <span>

#include "Assembly/Timeline.h"
#include "Audio/AudioBuffer.h"
#include "Config/Config.h"

namespace lessampler {

    /*
     * Whole-song neural rendering. Both functions throw when the neural
     * backend is not compiled in or no model is configured.
     */
    [[nodiscard]] bool SongRendererAvailable() noexcept;

    /*
     * Re-render an assembled mix as one continuous timeline.
     */
    [[nodiscard]] AudioBuffer PolishSong(std::span<const double> samples, int sample_rate, const Config &configure);

    /*
     * Assemble note renders as mel/F0 features and run the vocoder once. This
     * keeps the per-note timbre instead of resynthesizing a finished mix.
     * smooth_joins crossfades connected notes and matches their level.
     */
    [[nodiscard]] AudioBuffer RenderTimeline(std::span<const TimelineNote> notes, int sample_rate,
                                             double peak_limit, bool smooth_joins, const Config &configure);

}// namespace lessampler

#endif//LESSAMPLER_SYNTHESIS_SONGRENDERER_H
