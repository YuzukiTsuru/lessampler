/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/World/WorldAnalyzer.h"

#include <algorithm>
#include <atomic>
#include <thread>
#include <utility>
#include <vector>

#include <world/cheaptrick.h>
#include <world/d4c.h>

#include "Core/Error.h"
#include "Core/Log.h"
#include "Core/Timer.h"
#include "Pitch/F0EstimatorFactory.h"
#include "Pitch/F0Repair.h"
#include "Synthesis/World/BreathyVoice.h"

namespace lessampler {

    namespace {

        void estimate_envelope(std::span<const double> x, std::span<const double> time_axis,
                               const Config &configure, WorldModel &model) {
            CheapTrickOption option{};
            InitializeCheapTrickOption(model.fs, &option);

            option.f0_floor = configure.f0_cheap_trick_floor;
            option.fft_size = [&]() {
                if (configure.custom_fft_size) {
                    return configure.fft_size;
                }
                return GetFFTSizeForCheapTrick(model.fs, &option);
            }();

            model.fft_size = option.fft_size;
            model.w_length = model.fft_size / 2 + 1;
            const int w_length = model.fft_size / 2 + 1;
            model.spectrogram.assign(model.f0.size(), static_cast<std::size_t>(w_length), 0.0);

            auto pointers = model.spectrogram.row_pointers();
            CheapTrick(x.data(), static_cast<int>(x.size()), model.fs, time_axis.data(), model.f0.data(),
                       static_cast<int>(model.f0.size()), &option, pointers.data());
        }

        void estimate_aperiodicity(std::span<const double> x, std::span<const double> time_axis,
                                   const Config &configure, int max_workers, WorldModel &model) {
            D4COption option{};
            InitializeD4COption(&option);
            option.threshold = configure.ap_threshold;

            const int w_length = model.fft_size / 2 + 1;
            const auto frame_count = static_cast<int>(model.f0.size());
            model.aperiodicity.assign(model.f0.size(), static_cast<std::size_t>(w_length), 0.0);

            auto pointers = model.aperiodicity.row_pointers();
            if (frame_count <= 0) {
                return;
            }

            // D4C works one frame at a time. Use a fixed eight-block partition so the
            // random-safeguard sequence is independent of the worker count, then let a
            // bounded number of threads drain those blocks.
            constexpr int fixed_chunks = 8;
            const int chunk_count = std::min(fixed_chunks, frame_count);
            const int chunk = (frame_count + chunk_count - 1) / chunk_count;
            const int workers = max_workers > 0 ? std::min(max_workers, chunk_count) : chunk_count;
            const auto process_chunk = [&](int index) {
                const int start = index * chunk;
                if (start >= frame_count) {
                    return;
                }
                const int count = std::min(chunk, frame_count - start);
                D4C(x.data(), static_cast<int>(x.size()), model.fs, time_axis.data() + start,
                    model.f0.data() + start, count, model.fft_size, &option,
                    pointers.data() + start);
            };

            if (workers <= 1) {
                for (int index = 0; index < chunk_count; ++index) {
                    process_chunk(index);
                }
                return;
            }

            std::atomic<int> next{0};
            std::vector<std::jthread> threads;
            threads.reserve(static_cast<std::size_t>(workers - 1));
            const auto worker = [&]() {
                while (true) {
                    const int index = next.fetch_add(1, std::memory_order_relaxed);
                    if (index >= chunk_count) {
                        return;
                    }
                    process_chunk(index);
                }
            };
            for (int i = 1; i < workers; ++i) {
                threads.emplace_back(worker);
            }
            worker();
            threads.clear();
        }

    }// namespace

    WorldModel AnalyzeWorld(std::span<const double> samples, int sample_rate, const Config &configure,
                            int max_workers) {
        if (samples.empty()) {
            throw parameter_error("Empty audio input");
        }

        WorldModel model;
        model.x_length = samples.size();
        model.fs = sample_rate;

        Timer timer;
        timer.SetTimer();
        const auto f0_config = ResolveF0EstimatorConfig(configure, configure.vocoder);
        const auto estimator = CreateF0Estimator(f0_config.f0_estimator, f0_config);
        auto track = estimator->Estimate(samples, sample_rate, f0_config);
        RepairF0Track(track);
        UnvoiceBreaths(track, samples, sample_rate);
        model.frame_period = track.frame_period;
        model.f0 = std::move(track.f0);
        LOG_EVAL << timer.GetTimer("F0 Estimation: ");

        timer.SetTimer();
        estimate_envelope(samples, track.time_axis, configure, model);
        LOG_EVAL << timer.GetTimer("Spectral Envelope Estimation: ");

        timer.SetTimer();
        estimate_aperiodicity(samples, track.time_axis, configure, max_workers, model);
        RestoreBreathyVoice(samples, model);
        LOG_EVAL << timer.GetTimer("Aperiodicity Estimation: ");
        return model;
    }

}// namespace lessampler
