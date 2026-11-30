//
// Created by crizz on 17.11.26.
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
#include <memory>

#include <open_bloomrf/access/trace_mask.hpp>
#include <open_bloomrf/dyadic/trace_level.hpp>

namespace bloomrf {

    class TraceMaskStrategy {
    public:
        virtual ~TraceMaskStrategy() = default;

        [[nodiscard]] virtual TraceMask mask_for(
            std::uint64_t key,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept = 0;

        [[nodiscard]] virtual TraceMask mask_for(
            std::uint64_t lkey,
            std::uint64_t rkey,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept = 0;

    protected:
        [[nodiscard]] static constexpr TraceMask point_from_bit_index(
            std::uint16_t bitshift,
            std::uint16_t width) noexcept {
            if (width <= 64) {
                return {std::uint64_t{1} << bitshift};
            }
            std::array<std::uint64_t, 8> words{};
            words[bitshift >> 6] |= (std::uint64_t{1} << (bitshift & 63));
            return {words};
        }
        [[nodiscard]] static constexpr TraceMask range_from_bit_index(
            std::uint16_t lower,
            std::uint16_t upper,
            std::uint16_t width) noexcept {

            assert(lower <= upper && upper < 512);

            auto mask64 = [](std::uint16_t lo, std::uint16_t hi) constexpr noexcept -> std::uint64_t {
                return (~std::uint64_t{0} << lo) & (~std::uint64_t{0} >> (63 - hi));
            };

            if (width <= 64) {
                return {mask64(lower, upper)};
            }

            std::array<std::uint64_t, 8> words{};
            const std::size_t first_word = lower >> 6;
            const std::size_t last_word  = upper >> 6;

            if (first_word == last_word) {
                words[first_word] = mask64(lower & 63, upper & 63);
            } else {
                words[first_word] = ~std::uint64_t{0} << (lower & 63);

                for (std::size_t w = first_word + 1; w < last_word; ++w) {
                    words[w] = ~std::uint64_t{0};
                }
                words[last_word] = ~std::uint64_t{0} >> (63 - (upper & 63));
            }

            return {words};
        }

    };


} // namespace bloomrf