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

namespace open_bloomrf {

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

        [[nodiscard]] virtual TraceMask normalize(
            TraceMask mask,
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

        [[nodiscard]] static constexpr  TraceMask shift_to_first_offset(
            TraceMask mask,
            std::uint8_t subword,
            const TraceLevel& level) noexcept {

            const std::uint16_t width = level.width();
            assert(subword < (width > 64 ? 512 : 64) / width);

            if (width <= 64) {
                return {mask.word() >> (subword * width)};
            }
            if (subword == 0) {
                return mask;
            }
            const std::size_t word_count = width / 64;
            const std::size_t word_offset = subword * word_count;
            const auto src = mask.words();

            std::array<std::uint64_t, 8> words{};
            for (std::size_t i = 0; i < word_count; ++i) {
                words[i] = src[word_offset + i];
            }
            return {words};
        }

        [[nodiscard]] static constexpr  TraceMask shift_to_subword_offset(
            TraceMask mask,
            std::uint8_t subword,
            const TraceLevel& level) noexcept {

            const std::uint16_t width = level.width();
            assert(subword < (width > 64 ? 512 : 64) / width);

            if (width <= 64) {
                return {mask.word() << (subword * width)};
            }
            if (subword == 0) {
                return mask;
            }
            const std::size_t word_count = width / 64;
            const std::size_t word_offset = subword * word_count;
            const auto src = mask.words();

            std::array<std::uint64_t, 8> words{};
            for (std::size_t i = 0; i < word_count; ++i) {
                words[word_offset + i] = src[i];
            }
            return {words};
        }


    };


} // namespace bloomrf