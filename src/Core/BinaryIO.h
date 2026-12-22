/*
 * Copyright (c) 2022. YuzukiTsuru <GloomyGhost@GloomyGhost.com>.
 * lessampler is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License v3.0 as published by
 *  the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU Lesser General Public License v3.0
 * along with lessampler. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef LESSAMPLER_CORE_BINARYIO_H
#define LESSAMPLER_CORE_BINARYIO_H

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <istream>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include "Core/Error.h"

namespace lessampler {

    using FileMagic = std::array<char, 4>;

    /*
     * Little-endian writer for the analysis cache files. format names the
     * file type in error messages.
     */
    class BinaryWriter {
    public:
        BinaryWriter(std::ostream &stream, std::string format) : stream_(stream), format_(std::move(format)) {}

        template<typename T>
        void Scalar(T value) {
            static_assert(std::is_trivially_copyable_v<T>);
            std::array<std::byte, sizeof(T)> bytes{};
            std::memcpy(bytes.data(), &value, sizeof(T));
            if constexpr (std::endian::native == std::endian::big) {
                std::ranges::reverse(bytes);
            }
            stream_.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }

        template<typename T>
        void Array(std::span<const T> values) {
            if constexpr (std::endian::native == std::endian::little) {
                if (!values.empty()) {
                    stream_.write(reinterpret_cast<const char *>(values.data()),
                                  static_cast<std::streamsize>(values.size_bytes()));
                }
            } else {
                for (T value: values) {
                    Scalar<T>(value);
                }
            }
        }

        void Magic(const FileMagic &magic);

        void String(std::string_view value);

    private:
        std::ostream &stream_;
        std::string format_;
    };

    /*
     * Counterpart of BinaryWriter. Every read throws on truncated input.
     */
    class BinaryReader {
    public:
        BinaryReader(std::istream &stream, std::string format) : stream_(stream), format_(std::move(format)) {}

        template<typename T>
        [[nodiscard]] T Scalar() {
            static_assert(std::is_trivially_copyable_v<T>);
            std::array<std::byte, sizeof(T)> bytes{};
            Bytes(reinterpret_cast<char *>(bytes.data()), bytes.size());
            if constexpr (std::endian::native == std::endian::big) {
                std::ranges::reverse(bytes);
            }
            T value{};
            std::memcpy(&value, bytes.data(), sizeof(T));
            return value;
        }

        template<typename T>
        void Array(std::span<T> values) {
            if constexpr (std::endian::native == std::endian::little) {
                if (!values.empty()) {
                    Bytes(reinterpret_cast<char *>(values.data()), values.size_bytes());
                }
            } else {
                for (T &value: values) {
                    value = Scalar<T>();
                }
            }
        }

        void Magic(const FileMagic &expected, std::string_view what);

        [[nodiscard]] std::string String();

        // Bytes left in the file; bounds allocations sized by file content.
        [[nodiscard]] std::uint64_t Remaining();

    private:
        void Bytes(char *data, std::size_t size);

        std::istream &stream_;
        std::string format_;
    };

    /*
     * Write through a unique temporary file and rename it over path, so
     * concurrent readers never see a partial file. The temporary is removed
     * when write or the rename fails.
     */
    void WriteFileAtomically(const std::filesystem::path &path, const std::function<void(std::ostream &)> &write);

}// namespace lessampler

#endif//LESSAMPLER_CORE_BINARYIO_H
