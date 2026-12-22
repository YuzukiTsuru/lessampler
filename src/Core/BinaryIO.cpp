/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Core/BinaryIO.h"

#include <chrono>
#include <format>
#include <fstream>
#include <system_error>
#include <thread>

namespace lessampler {

    namespace {

        constexpr std::uint32_t kMaxStringLength = 4096;

    }// namespace

    void BinaryWriter::Magic(const FileMagic &magic) {
        stream_.write(magic.data(), static_cast<std::streamsize>(magic.size()));
    }

    void BinaryWriter::String(std::string_view value) {
        if (value.size() > kMaxStringLength) {
            throw parameter_error("String is too long for " + format_);
        }
        Scalar<std::uint32_t>(static_cast<std::uint32_t>(value.size()));
        stream_.write(value.data(), static_cast<std::streamsize>(value.size()));
    }

    void BinaryReader::Bytes(char *data, std::size_t size) {
        stream_.read(data, static_cast<std::streamsize>(size));
        if (!stream_) {
            throw audio_file_error("truncated " + format_ + " file");
        }
    }

    void BinaryReader::Magic(const FileMagic &expected, std::string_view what) {
        FileMagic actual{};
        stream_.read(actual.data(), static_cast<std::streamsize>(actual.size()));
        if (!stream_ || actual != expected) {
            throw header_check_error(std::string(what), std::string(expected.data(), expected.size()));
        }
    }

    std::string BinaryReader::String() {
        const auto length = Scalar<std::uint32_t>();
        if (length > kMaxStringLength) {
            throw audio_file_error("Invalid string length in " + format_ + " file");
        }
        std::string value(length, '\0');
        Bytes(value.data(), value.size());
        return value;
    }

    std::uint64_t BinaryReader::Remaining() {
        const auto position = stream_.tellg();
        if (position < 0) {
            throw audio_file_error("Cannot determine " + format_ + " file position");
        }
        stream_.seekg(0, std::ios::end);
        const auto end = stream_.tellg();
        stream_.seekg(position);
        if (end < position) {
            throw audio_file_error("Truncated " + format_ + " file");
        }
        return static_cast<std::uint64_t>(end - position);
    }

    void WriteFileAtomically(const std::filesystem::path &path, const std::function<void(std::ostream &)> &write) {
        auto temporary = path;
        temporary += std::format(".{}-{}.tmp",
                                 std::hash<std::thread::id>{}(std::this_thread::get_id()),
                                 std::chrono::steady_clock::now().time_since_epoch().count());
        try {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            if (!out) {
                throw file_open_error(temporary.string());
            }
            write(out);
            out.close();
            if (!out) {
                throw file_open_error(temporary.string());
            }

            std::error_code error;
            std::filesystem::rename(temporary, path, error);
            if (error) {
                // Windows does not replace an existing file with rename().
                std::error_code remove_error;
                std::filesystem::remove(path, remove_error);
                error.clear();
                std::filesystem::rename(temporary, path, error);
            }
            if (error) {
                throw file_open_error(path.string());
            }
        } catch (...) {
            std::error_code cleanup_error;
            std::filesystem::remove(temporary, cleanup_error);
            throw;
        }
    }

}// namespace lessampler
