/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Assembly/Mixer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "Audio/Level.h"
#include "Audio/WavFile.h"
#include "Core/Error.h"
#include "Core/Units.h"

namespace lessampler {

    namespace {

        double channel_value(const InterleavedBuffer &input, std::size_t frame, std::size_t output_channel, std::size_t output_channels) {
            const auto input_channels = static_cast<std::size_t>(input.channels);
            if (input_channels == 0) {
                return 0.0;
            }
            if (input_channels == 1) {
                return input.samples[frame];
            }
            if (output_channels == 1 || output_channel >= input_channels) {
                double sum = 0.0;
                for (std::size_t channel = 0; channel < input_channels; ++channel) {
                    sum += input.samples[frame * input_channels + channel];
                }
                return sum / static_cast<double>(input_channels);
            }
            return input.samples[frame * input_channels + output_channel];
        }

    }// namespace

    InterleavedBuffer Mixer::LoadOrCreate(const std::filesystem::path &output, int fallback_rate, int fallback_channels) {
        std::error_code error;
        const bool exists = std::filesystem::exists(output, error);
        if (exists && !error) {
            const auto size = std::filesystem::file_size(output, error);
            if (!error && size > 0) {
                auto frames = WavFile::ReadFrames(output);
                if (frames.channels <= 0 || frames.sample_rate <= 0) {
                    throw audio_file_error("invalid output WAV layout: " + output.string());
                }
                return InterleavedBuffer{std::move(frames.samples), frames.sample_rate, frames.channels};
            }
        }

        if (fallback_rate <= 0 || fallback_channels <= 0) {
            throw audio_file_error("no valid output layout for " + output.string());
        }
        return InterleavedBuffer{{}, fallback_rate, fallback_channels};
    }

    void Mixer::AppendAt(InterleavedBuffer &output, const MixSegment &segment, std::int64_t position_samples) {
        if (output.channels <= 0 || output.sample_rate <= 0) {
            throw audio_file_error("output buffer has no valid WAV layout");
        }
        if (segment.length_ms <= 0.0) {
            return;
        }

        const auto length_samples = MillisecondsToSamples(segment.length_ms, output.sample_rate);
        if (length_samples <= 0) {
            return;
        }

        std::optional<InterleavedBuffer> input;
        std::error_code error;
        if (std::filesystem::exists(segment.input, error) && !error) {
            input = WavFile::ReadFrames(segment.input);
            if (input->sample_rate != output.sample_rate) {
                throw audio_file_error("sample rate mismatch: " + segment.input.string() + " is " + std::to_string(input->sample_rate) +
                                       " Hz, output is " + std::to_string(output.sample_rate) + " Hz");
            }
        }

        const auto gains = segment.envelope.GainCurve(static_cast<std::size_t>(length_samples), output.sample_rate);
        const auto skip_samples = MillisecondsToSamples(segment.skip_ms, output.sample_rate);

        const std::int64_t drop = position_samples < 0 ? -position_samples : 0;
        if (drop >= length_samples) {
            return;
        }
        const std::int64_t start = std::max<std::int64_t>(0, position_samples);
        const std::int64_t count = length_samples - drop;

        const auto output_channels = static_cast<std::size_t>(output.channels);
        const auto old_frames = output.frames();
        const auto required_frames = static_cast<std::size_t>(start) + static_cast<std::size_t>(count);
        if (required_frames > old_frames) {
            output.resize_frames(required_frames);
        }

        const auto requested_declick = segment.declick_ms > 0.0
                                               ? static_cast<std::int64_t>(std::llround(
                                                         segment.declick_ms * static_cast<double>(output.sample_rate) / 1000.0))
                                               : 0;
        const std::int64_t declick = std::clamp<std::int64_t>(requested_declick, 0, count / 2);
        const auto declick_gain = [declick](std::int64_t position) {
            if (declick < 2) {
                return 1.0;
            }
            const double phase = static_cast<double>(position) / static_cast<double>(declick - 1);
            return 0.5 * (1.0 - std::cos(std::numbers::pi * phase));
        };

        for (std::int64_t offset = 0; offset < count; ++offset) {
            const std::int64_t envelope_index = drop + offset;
            const std::int64_t input_index = skip_samples + envelope_index;
            double gain = gains[static_cast<std::size_t>(envelope_index)];
            if (declick >= 2) {
                if (drop == 0 && offset < declick) {
                    gain *= declick_gain(offset);
                }
                const std::int64_t from_tail = count - 1 - offset;
                if (from_tail < declick) {
                    gain *= declick_gain(from_tail);
                }
            }
            const auto output_frame = static_cast<std::size_t>(start + offset);

            for (std::size_t channel = 0; channel < output_channels; ++channel) {
                double value = 0.0;
                if (input && input_index >= 0 && static_cast<std::size_t>(input_index) < input->frames()) {
                    value = channel_value(*input, static_cast<std::size_t>(input_index), channel, output_channels);
                }
                output.samples[output_frame * output_channels + channel] += value * gain;
            }
        }
    }

    void Mixer::AppendRelative(InterleavedBuffer &output, const MixSegment &segment, double overlap_ms) {
        if (output.channels <= 0 || output.sample_rate <= 0) {
            throw audio_file_error("output buffer has no valid WAV layout");
        }
        const auto overlap_samples = static_cast<std::int64_t>(
                std::llround(overlap_ms * static_cast<double>(output.sample_rate) / 1000.0));
        const auto position = static_cast<std::int64_t>(output.frames()) - overlap_samples;
        AppendAt(output, segment, position);
    }

    void Mixer::Write(const InterleavedBuffer &output, const std::filesystem::path &path, double peak_limit) {
        if (output.samples.empty() || output.channels <= 0 || output.sample_rate <= 0) {
            throw audio_file_error("refusing to write an empty WAV: " + path.string());
        }

        double gain = 1.0;
        if (peak_limit > 0.0) {
            const double peak = Peak(output.samples);
            if (peak > peak_limit) {
                gain = peak_limit / peak;
            }
        }

        std::vector<double> samples(output.samples.size());
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const double value = std::isfinite(output.samples[i]) ? output.samples[i] * gain : 0.0;
            samples[i] = std::clamp(value, -1.0, 1.0);
        }

        WavFile::WriteFrames(path, samples, output.sample_rate, output.channels);
    }

}// namespace lessampler
