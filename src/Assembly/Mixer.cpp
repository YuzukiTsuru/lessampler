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
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "Assembly/JoinPlanner.h"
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

        // A missing file is silence, as UTAU uses them for rests.
        std::optional<InterleavedBuffer> read_input(const std::filesystem::path &path, int sample_rate) {
            std::error_code error;
            if (!std::filesystem::exists(path, error) || error) {
                return std::nullopt;
            }
            auto input = WavFile::ReadFrames(path);
            if (input.sample_rate != sample_rate) {
                throw audio_file_error("sample rate mismatch: " + path.string() + " is " + std::to_string(input.sample_rate) +
                                       " Hz, output is " + std::to_string(sample_rate) + " Hz");
            }
            return input;
        }

        /*
         * Add gains.size() frames of input, from offset on, at position. The
         * part before the start of the song is dropped. head_fade and
         * tail_fade are de-click lengths in samples for the free edges.
         */
        void place(InterleavedBuffer &output, const InterleavedBuffer *input, std::int64_t offset,
                   std::span<const double> gains, std::int64_t position, std::int64_t head_fade, std::int64_t tail_fade) {
            const auto length = static_cast<std::int64_t>(gains.size());
            const std::int64_t drop = position < 0 ? -position : 0;
            if (drop >= length) {
                return;
            }
            const std::int64_t start = std::max<std::int64_t>(0, position);
            const std::int64_t count = length - drop;

            const auto output_channels = static_cast<std::size_t>(output.channels);
            const auto required_frames = static_cast<std::size_t>(start) + static_cast<std::size_t>(count);
            if (required_frames > output.frames()) {
                output.resize_frames(required_frames);
            }

            // The fade spans both end points: gain 0 at the edge, 1 at width - 1.
            const auto declick = [count](std::int64_t distance, std::int64_t width) {
                width = std::clamp<std::int64_t>(width, 0, count / 2);
                if (width < 2 || distance >= width) {
                    return 1.0;
                }
                const double phase = static_cast<double>(distance) / static_cast<double>(width - 1);
                return 0.5 * (1.0 - std::cos(std::numbers::pi * phase));
            };

            for (std::int64_t frame = 0; frame < count; ++frame) {
                const std::int64_t input_index = offset + drop + frame;
                double gain = gains[static_cast<std::size_t>(drop + frame)];
                if (drop == 0) {
                    gain *= declick(frame, head_fade);
                }
                gain *= declick(count - 1 - frame, tail_fade);
                if (input == nullptr || input_index < 0 || static_cast<std::size_t>(input_index) >= input->frames()) {
                    continue;
                }
                const auto output_frame = static_cast<std::size_t>(start + frame);
                for (std::size_t channel = 0; channel < output_channels; ++channel) {
                    output.samples[output_frame * output_channels + channel] +=
                            channel_value(*input, static_cast<std::size_t>(input_index), channel, output_channels) * gain;
                }
            }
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

        const auto input = read_input(segment.input, output.sample_rate);
        const auto gains = segment.envelope.GainCurve(static_cast<std::size_t>(length_samples), output.sample_rate);
        const auto skip_samples = MillisecondsToSamples(segment.skip_ms, output.sample_rate);

        const auto edge = segment.declick_ms > 0.0
                                  ? static_cast<std::int64_t>(std::llround(
                                            segment.declick_ms * static_cast<double>(output.sample_rate) / 1000.0))
                                  : 0;
        place(output, input ? &*input : nullptr, skip_samples, gains, position_samples, edge, edge);
    }

    void Mixer::AppendJoined(InterleavedBuffer &output, std::span<const TimelineNote> notes) {
        if (output.channels <= 0 || output.sample_rate <= 0) {
            throw audio_file_error("output buffer has no valid WAV layout");
        }
        const int rate = output.sample_rate;
        const auto edge = MillisecondsToSamples(MixSegment{}.declick_ms, rate);

        // A note's gains depend on both neighbours, so it is mixed once the
        // next one is loaded. Only two renders are in memory at a time.
        struct Pending {
            std::optional<InterleavedBuffer> input;
            std::vector<double> mono;
            JoinNote note;
            std::optional<Join> head;
        };
        const auto finish = [&](const Pending &pending, const std::optional<Join> &tail) {
            const auto gains = JoinedGains(pending.note, pending.head ? &*pending.head : nullptr,
                                           tail ? &*tail : nullptr, rate);
            place(output, pending.input ? &*pending.input : nullptr, pending.note.offset, gains,
                  pending.note.position, pending.head ? 0 : edge, tail ? 0 : edge);
        };

        std::optional<Pending> previous;
        for (const auto &source: notes) {
            const auto length = MillisecondsToSamples(source.length_ms, rate);
            if (length <= 0) {
                continue;
            }
            Pending current;
            current.input = read_input(source.input, rate);
            if (current.input) {
                current.mono.resize(current.input->frames());
                for (std::size_t frame = 0; frame < current.mono.size(); ++frame) {
                    current.mono[frame] = channel_value(*current.input, frame, 0, 1);
                }
            }
            current.note = JoinNote{current.mono, std::llround(source.position_ms * static_cast<double>(rate) / 1000.0),
                                    MillisecondsToSamples(source.skip_ms, rate), length, source.envelope};
            if (previous && source.connected && previous->input && current.input) {
                current.head = PlanJoin(previous->note, current.note, rate);
            }
            if (current.head) {
                current.note.offset -= current.head->shift;
            }
            if (previous) {
                finish(*previous, current.head);
            }
            // Moving the vector keeps its storage, so note.samples stays valid.
            previous = std::move(current);
        }
        if (previous) {
            finish(*previous, std::nullopt);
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
