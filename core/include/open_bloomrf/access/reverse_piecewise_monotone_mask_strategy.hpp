//
// Created by crizz on 29.11.26.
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

#include <open_bloomrf/access/trace_mask.hpp>
#include <open_bloomrf/access/trace_mask_strategy.hpp>
#include <open_bloomrf/dyadic/trace_level.hpp>

namespace open_bloomrf {

    class ReversePiecewiseMonotoneTraceMaskStrategy final : public TraceMaskStrategy {
    public:
        [[nodiscard]] TraceMask mask_for(
            std::uint64_t key,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept override {
            const auto width = level.width();
            const auto h_sub = level.subkey_helper();

            assert(subword < (width > 64 ? 512 : 64) / width);

            return point_from_bit_index(h_sub - (key & h_sub) + subword * width, width);
        }

        [[nodiscard]] TraceMask mask_for(
            std::uint64_t lkey,
            std::uint64_t rkey,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept override {
            const auto width = level.width();
            const auto h_sub = level.subkey_helper();

            assert(subword < (width > 64 ? 512 : 64) / width);

            if (lkey == rkey)
                return point_from_bit_index(h_sub - (lkey & h_sub) + subword * width, width);

            return range_from_bit_index(h_sub - (rkey & h_sub) + subword * width,
                h_sub - (lkey & h_sub) + subword * width, width);
        }

        [[nodiscard]] TraceMask normalize(
            TraceMask mask,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept override {
            const std::uint16_t width = level.width();

            if (width <= 64) {
                const std::uint64_t shifted = mask.word() >> (subword * width);
                return {reverse_bits64(shifted) >> (64 - width)};
            }

            const std::size_t word_count = width / 64;
            const std::size_t word_offset = subword * word_count;
            const auto src = mask.words();

            std::array<std::uint64_t, 8> words{};
            for (std::size_t i = 0; i < word_count; ++i) {
                words[i] = reverse_bits64(src[word_offset + (word_count - 1 - i)]);
            }
            return {words};
        }
    private:
        [[nodiscard]] static constexpr std::uint64_t reverse_bits64(std::uint64_t x) noexcept {
#if defined(__clang__)
            return __builtin_bitreverse64(x);
#else
            x = std::byteswap(x);
            x = ((x & 0x0F0F0F0F0F0F0F0FULL) << 4) | ((x & 0xF0F0F0F0F0F0F0F0ULL) >> 4);
            x = ((x & 0x3333333333333333ULL) << 2) | ((x & 0xCCCCCCCCCCCCCCCCULL) >> 2);
            x = ((x & 0x5555555555555555ULL) << 1) | ((x & 0xAAAAAAAAAAAAAAAAULL) >> 1);
            return x;
#endif
        }
    };

} // namespace bloomrf