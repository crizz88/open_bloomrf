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
        [[nodiscard]] static constexpr TraceMask from_bit_index(std::uint16_t bitshift, std::uint16_t width) noexcept {
            if (width < 64) {
                return {std::uint64_t{1} << bitshift};
            }
            std::array<std::uint64_t, 8> words{};
            words[bitshift >> 6] |= (std::uint64_t{1} << (bitshift & 63));
            return {words};
        }

    };


} // namespace bloomrf