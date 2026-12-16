//
// Created by crizz on 21.10.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <stdexcept>

#include "serializable.hpp"

namespace open_bloomrf {

    enum class StorageAreaType : std::uint8_t {
        None = 0,
        Exact = 1,
        Mid = 2,
        Tail = 3,
    };

    class StorageRegion {
    private:
        const std::uint64_t byte_offset_;
        const std::uint64_t byte_length_;
        const std::uint64_t end_byte_;

    public:
        StorageRegion(std::uint64_t offset = 0, std::uint64_t length = 0) noexcept
        : byte_offset_{offset}, byte_length_{length}, end_byte_{offset + length} {}

        [[nodiscard]] constexpr std::uint64_t byte_offset() const noexcept { return byte_offset_; }
        [[nodiscard]] constexpr std::uint64_t byte_length() const noexcept { return byte_length_; }
        [[nodiscard]] constexpr std::uint64_t end_byte() const noexcept { return end_byte_; }

        [[nodiscard]] constexpr bool contains(std::uint64_t byte_offset) const noexcept {
            return byte_offset >= byte_offset_ && byte_offset < end_byte_;
        }

    };


    class StorageLayout {
    public:
        static StorageLayout flat(std::uint32_t filter_size_bytes);

        static StorageLayout segmented(
            std::uint32_t filter_size_bytes,
            std::uint32_t exact_bytes,
            std::uint32_t middle_bytes);

        [[nodiscard]] StorageRegion region_for(StorageAreaType type) const;

        [[nodiscard]] constexpr std::uint32_t filter_size_bytes() const noexcept {
            return filter_size_bytes_;
        }

        [[nodiscard]] constexpr bool is_segmented() const noexcept {
            return mode_ == Mode::Segmented;
        }

        [[nodiscard]] static constexpr std::array<StorageAreaType, 3> segmented_areas() {
            return {StorageAreaType::Exact, StorageAreaType::Mid, StorageAreaType::Tail};
        }

        [[nodiscard]] std::vector<std::uint8_t> serialize() const {
            std::vector<std::uint8_t> out(25, 0);
            const std::uint64_t total = filter_size_bytes();
            const std::uint64_t exact = exact_.byte_length();
            const std::uint64_t mid   = mid_.byte_length();
            out[0] = mode_ == Mode::Flat ? 1 : 0;
            std::memcpy(out.data() + 1,  &total, sizeof(total));
            std::memcpy(out.data() + 9,  &exact, sizeof(exact));
            std::memcpy(out.data() + 17, &mid,   sizeof(mid));
            return out;
        }

        [[nodiscard]] static StorageLayout deserialize(std::span<const std::uint8_t> buf) {
            if (buf.size() < 25) {
                throw std::invalid_argument("StorageLayout buffer too small (expected 25 bytes).");
            }
            const bool flat = (buf[0] != 0);
            std::uint64_t total = 0, exact = 0, mid = 0;
            std::memcpy(&total, buf.data() + 1,  sizeof(total));
            std::memcpy(&exact, buf.data() + 9,  sizeof(exact));
            std::memcpy(&mid,   buf.data() + 17, sizeof(mid));
            return flat ? StorageLayout::flat(total) : StorageLayout::segmented(total, exact, mid);
        }

    private:

        enum class Mode : std::uint8_t {
            Flat,
            Segmented,
        };
        constexpr StorageLayout(
            Mode mode,
            std::uint32_t filter_size_bytes,
            StorageRegion whole_filter,
            StorageRegion exact = {},
            StorageRegion mid = {},
            StorageRegion tail = {}) noexcept;

        constexpr void require_segmented() const {
            if (mode_ != Mode::Segmented) {
                throw std::invalid_argument(
                    "storage area is not available in flat layout");
            }
        }

        Mode mode_;
        std::uint32_t filter_size_bytes_;

        StorageRegion whole_filter_;
        StorageRegion exact_;
        StorageRegion mid_;
        StorageRegion tail_;
    };

    static_assert(Serializable<StorageLayout>);
}
