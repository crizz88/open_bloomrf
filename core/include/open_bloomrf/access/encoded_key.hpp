//
// Created by crizz on 18.11.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */



#pragma once
#include <cstdint>
#include <cmath>
#include <stdfloat>
#include <string_view>
#include <tuple>


namespace bloomrf {
    class EncodedKey {
    public:
        explicit EncodedKey(const std::int64_t key) noexcept : key_(encode_signed(key)) {}
        explicit EncodedKey(const std::uint64_t key) noexcept : key_{key} {}
        explicit EncodedKey(const std::float64_t key) noexcept : key_{encode_float(key)} {}
        explicit EncodedKey(const std::tuple<std::uint32_t, std::uint32_t> &key) noexcept : key_{encode_32bit_tuple(key)} {}

        [[nodiscard]] uint64_t key() const noexcept {
            return key_;
        }

    private:

        constexpr static uint64_t signbit = 1ULL << 63;
        uint64_t key_;

        struct Tag {};

        friend class StringKeyEncoder;

        constexpr explicit EncodedKey(std::uint64_t raw, Tag) noexcept
            : key_{raw}
        {
        }

        static uint64_t encode_signed(std::int64_t const key) noexcept {
            return static_cast<std::uint64_t>(key) ^ signbit;
        }
        static uint64_t encode_float(std::float64_t const key) noexcept {
            auto k = std::bit_cast<uint64_t>(key);
            if (std::isnan(key)) {
                return std::numeric_limits<std::uint64_t>::max();
            }
            return k & signbit ? ~k : k ^ signbit;
        }
        static uint64_t encode_32bit_tuple(std::tuple<uint32_t, uint32_t> key) noexcept {
            return (static_cast<uint64_t>(std::get<0>(key)) << 32) | std::get<1>(key);
        }
    };

    class StringKeyEncoder {
    public:
        explicit StringKeyEncoder(
            std::uint64_t hashed_levels) noexcept
            : suffix_mask_{(1ULL << hashed_levels) - 1}
        {
        }

        [[nodiscard]] EncodedKey encode(std::string_view key) const noexcept {
            size_t s = key.size();

            if (s == 0) {
                return EncodedKey(0, EncodedKey::Tag{});
            }

            uint64_t swapped = std::byteswap(*std::bit_cast<const uint64_t*>(
                s > sizeof(swapped) ? key.data() + key.size() - sizeof(swapped) : key.data()));

            if (s == sizeof(swapped)) {
                return EncodedKey(swapped, EncodedKey::Tag{});
            }

            if (s < sizeof(swapped)) {
                return EncodedKey(
                    swapped & ~((1ULL << ((sizeof(swapped) - s) * 8)) - 1),
                    EncodedKey::Tag{}
                    );
            }

            const size_t suffix_hash = std::hash<std::string_view>{}(key);
            return EncodedKey((swapped & ~suffix_mask_)
                | (suffix_hash & suffix_mask_),
                EncodedKey::Tag{});
        }

    private:
        std::uint64_t suffix_mask_;
    };
}
