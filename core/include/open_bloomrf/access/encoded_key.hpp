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
#include <stdexcept>
#include <cmath>
#include <cstring>
#include <stdfloat>
#include <string_view>
#include <tuple>


namespace open_bloomrf {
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

    template <typename T>
    concept RawKey = (std::integral<std::remove_cvref_t<T>> &&
            !std::same_as<std::remove_cvref_t<T>, bool> &&
            sizeof(std::remove_cvref_t<T>) <= sizeof(std::uint64_t)) ||
        std::same_as<std::remove_cvref_t<T>, double> ||
        std::same_as<std::remove_cvref_t<T>, std::tuple<std::uint32_t, std::uint32_t>>;


    class DefaultKeyEncoder {
    public:
        static constexpr bool is_string_encoder = false;
        [[nodiscard]] static constexpr std::uint8_t hashed_levels() noexcept { return 0; }

        template <RawKey K>
        [[nodiscard]] static EncodedKey encode(const K& key) noexcept {
            using CleanK = std::remove_cvref_t<K>;
            if constexpr (std::signed_integral<CleanK>) {
                return EncodedKey(static_cast<std::int64_t>(key));
            } else if constexpr (std::unsigned_integral<CleanK>) {
                return EncodedKey(static_cast<std::uint64_t>(key));
            } else {
                return EncodedKey(key);
            }
        }

        [[nodiscard]] static EncodedKey encode(EncodedKey key) noexcept {
            return key;
        }
    };

    class StringKeyEncoder {
    public:
        static constexpr bool is_string_encoder = true;
        explicit StringKeyEncoder(
            std::uint64_t hashed_levels)
            : suffix_mask_{compute_suffix_mask(hashed_levels)}
        {
            if (hashed_levels > 64)
                throw std::invalid_argument("Hashed levels must be <= 64.");
        }

        [[nodiscard]] constexpr std::uint8_t hashed_levels() const noexcept {
            return std::popcount(suffix_mask_);
        }


        [[nodiscard]] EncodedKey encode(std::string_view key) const noexcept {
            const std::size_t s = key.size();
            if (s == 0) {
                return EncodedKey(0ULL, EncodedKey::Tag{});
            }

            std::array<std::uint8_t, 8> buffer{};
            const std::size_t prefix_len = std::min(s, buffer.size());
            std::memcpy(buffer.data(), key.data(), prefix_len);

#pragma omp simd
            for (std::size_t i = 0; i < prefix_len; ++i) {
                const auto c = buffer[i];
                buffer[i] = (c >= 'A' && c <= 'Z') ? static_cast<std::uint8_t>(c | 0x20) : c;
            }

            const std::uint64_t prefix = std::byteswap(std::bit_cast<std::uint64_t>(buffer));

            if (s <= sizeof(std::uint64_t) || suffix_mask_ == 0) {
                return EncodedKey(prefix, EncodedKey::Tag{});
            }

            const std::uint64_t suffix_hash = fnv1a_lower(key);
            return EncodedKey(
                (prefix & ~suffix_mask_) | (suffix_hash & suffix_mask_),
                EncodedKey::Tag{});
        }

    private:
        std::uint64_t suffix_mask_;

        [[nodiscard]] static std::uint64_t compute_suffix_mask(std::uint64_t hashed_levels) noexcept {
            if (hashed_levels == 0) return 0;
            if (hashed_levels >= 64) return ~std::uint64_t{0};
            return (1ULL << hashed_levels) - 1;
        }

        [[nodiscard]] static std::uint64_t fnv1a_lower(std::string_view key) noexcept {
            std::uint64_t h = 0xcbf29ce484222325ULL;
            for (char raw_c : key) {
                auto c = static_cast<std::uint8_t>(raw_c);
                if (c >= 'A' && c <= 'Z') {
                    c |= 0x20;
                }
                h ^= c;
                h *= 0x100000001b3ULL;
            }
            return h;
        }

    };
}
