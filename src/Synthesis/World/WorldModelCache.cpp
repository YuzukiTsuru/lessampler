/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Synthesis/World/WorldModelCache.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <utility>

#include "Core/BinaryIO.h"
#include "Core/Error.h"
#include "Core/Log.h"
#include "Core/SourceFingerprint.h"

namespace lessampler {

    namespace {

        constexpr FileMagic kMagic{'L', 'S', 'A', 'M'};
        constexpr FileMagic kTrailer{'E', 'N', 'D', '2'};
        constexpr std::uint32_t kFormatVersion = 2;
        constexpr const char *kFormatName = ".lessaudio";
        constexpr std::uint64_t kMaxFrames = 10'000'000;
        constexpr std::uint64_t kMaxSamples = 100'000'000;

        struct ModelMetadata {
            std::uint32_t version = 0;
            std::string checksum;
            SourceFingerprint source;
            std::uint64_t x_length = 0;
            std::int32_t fs = 0;
            double frame_period = 0.0;
            std::uint32_t w_length = 0;
            std::uint32_t fft_size = 0;
            std::uint64_t f0_length = 0;
        };

        ModelMetadata read_metadata(BinaryReader &in) {
            in.Magic(kMagic, "model header");

            ModelMetadata metadata;
            metadata.version = in.Scalar<std::uint32_t>();
            if (metadata.version != kFormatVersion) {
                throw file_version_error("Unsupported .lessaudio format");
            }

            metadata.checksum = in.String();
            metadata.source.size = in.Scalar<std::uint64_t>();
            metadata.source.mtime = in.Scalar<std::int64_t>();
            metadata.x_length = in.Scalar<std::uint64_t>();
            metadata.fs = in.Scalar<std::int32_t>();
            metadata.frame_period = in.Scalar<double>();
            metadata.w_length = in.Scalar<std::uint32_t>();
            metadata.fft_size = in.Scalar<std::uint32_t>();
            metadata.f0_length = in.Scalar<std::uint64_t>();

            if (metadata.fs <= 0 || metadata.frame_period <= 0.0 || metadata.fft_size == 0 || metadata.w_length != metadata.fft_size / 2 + 1 || metadata.f0_length == 0 || metadata.f0_length > kMaxFrames || metadata.x_length > kMaxSamples) {
                throw audio_file_error("Invalid metadata in .lessaudio file");
            }

            return metadata;
        }

        void validate_against(const ModelMetadata &metadata, const Config &configure,
                              const SourceFingerprint &source) {
            if (metadata.checksum != configure.fingerprint()) {
                throw file_version_error("Configuration does not match .lessaudio checksum");
            }
            if (metadata.source.size != source.size || metadata.source.mtime != source.mtime) {
                throw file_version_error("Source WAV changed since .lessaudio was generated");
            }
        }

        Matrix read_frames(BinaryReader &in, std::uint64_t frame_count, std::uint32_t w_length) {
            const auto row_bytes = static_cast<std::uint64_t>(sizeof(std::uint32_t)) + static_cast<std::uint64_t>(w_length) * sizeof(double);
            if (frame_count > kMaxFrames || row_bytes == 0 || frame_count > in.Remaining() / row_bytes) {
                throw audio_file_error("Too many frames in .lessaudio file");
            }

            Matrix frames(static_cast<std::size_t>(frame_count), w_length);
            for (std::size_t i = 0; i < frames.rows(); ++i) {
                const auto row_length = in.Scalar<std::uint32_t>();
                if (row_length != w_length) {
                    throw audio_file_error("Invalid frame width in .lessaudio file");
                }
                in.Array<double>(frames[i]);
            }
            return frames;
        }

        void write_frames(BinaryWriter &out, const Matrix &frames) {
            out.Scalar<std::uint64_t>(static_cast<std::uint64_t>(frames.rows()));
            for (std::size_t i = 0; i < frames.rows(); ++i) {
                out.Scalar<std::uint32_t>(static_cast<std::uint32_t>(frames.cols()));
                out.Array<double>(frames[i]);
            }
        }

    }// namespace

    std::filesystem::path WorldCachePath(const std::filesystem::path &sample_path) {
        auto path = sample_path;
        path.replace_extension("lessaudio");
        return path;
    }

    bool WorldCacheIsCurrent(const std::filesystem::path &sample_path, const Config &configure) {
        const auto path = WorldCachePath(sample_path);
        if (!std::filesystem::exists(path)) {
            return false;
        }

        try {
            std::ifstream stream(path, std::ios::binary);
            if (!stream) {
                return false;
            }
            BinaryReader in(stream, kFormatName);
            validate_against(read_metadata(in), configure, FingerprintSource(sample_path));
            return true;
        } catch (const std::exception &error) {
            LOG_WARN << std::format("Audio model is not reusable: {}", error.what());
            return false;
        }
    }

    WorldModel LoadWorldCache(const std::filesystem::path &sample_path, const Config &configure) {
        const auto path = WorldCachePath(sample_path);
        std::ifstream stream(path, std::ios::binary);
        if (!stream) {
            throw file_open_error(path.string());
        }

        BinaryReader in(stream, kFormatName);
        const auto metadata = read_metadata(in);
        validate_against(metadata, configure, FingerprintSource(sample_path));

        if (metadata.f0_length > in.Remaining() / sizeof(double)) {
            throw audio_file_error("Truncated f0 data in .lessaudio file");
        }

        WorldModel model;
        model.x_length = static_cast<std::size_t>(metadata.x_length);
        model.fs = metadata.fs;
        model.frame_period = metadata.frame_period;
        model.w_length = static_cast<int>(metadata.w_length);
        model.fft_size = static_cast<int>(metadata.fft_size);
        model.f0.resize(static_cast<std::size_t>(metadata.f0_length));
        in.Array<double>(model.f0);

        const auto spectrogram_count = in.Scalar<std::uint64_t>();
        if (spectrogram_count != metadata.f0_length) {
            throw audio_file_error("Spectrogram frame count does not match f0 length");
        }
        model.spectrogram = read_frames(in, spectrogram_count, metadata.w_length);

        const auto aperiodicity_count = in.Scalar<std::uint64_t>();
        if (aperiodicity_count != metadata.f0_length) {
            throw audio_file_error("Aperiodicity frame count does not match f0 length");
        }
        model.aperiodicity = read_frames(in, aperiodicity_count, metadata.w_length);

        in.Magic(kTrailer, "model trailer");
        return model;
    }

    void SaveWorldCache(const std::filesystem::path &sample_path, const WorldModel &model, const Config &configure) {
        const auto source = FingerprintSource(sample_path);
        WriteFileAtomically(WorldCachePath(sample_path), [&](std::ostream &stream) {
            BinaryWriter out(stream, kFormatName);
            out.Magic(kMagic);
            out.Scalar<std::uint32_t>(kFormatVersion);
            out.String(configure.fingerprint());
            out.Scalar<std::uint64_t>(source.size);
            out.Scalar<std::int64_t>(source.mtime);
            out.Scalar<std::uint64_t>(static_cast<std::uint64_t>(model.x_length));
            out.Scalar<std::int32_t>(static_cast<std::int32_t>(model.fs));
            out.Scalar<double>(model.frame_period);
            out.Scalar<std::uint32_t>(static_cast<std::uint32_t>(model.w_length));
            out.Scalar<std::uint32_t>(static_cast<std::uint32_t>(model.fft_size));
            out.Scalar<std::uint64_t>(static_cast<std::uint64_t>(model.f0.size()));
            out.Array<double>(model.f0);
            write_frames(out, model.spectrogram);
            write_frames(out, model.aperiodicity);
            out.Magic(kTrailer);
        });
    }

}// namespace lessampler
