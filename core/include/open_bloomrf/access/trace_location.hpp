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

namespace bloomrf {
    class TraceLocation {
    public:
        constexpr TraceLocation(
            std::uint64_t word_index,
            std::uint64_t bit_shift,
            std::uint64_t word_count) noexcept
            : word_index_{word_index}
        , bit_shift_{bit_shift}
        , word_count_{word_count}
        {
        }

        [[nodiscard]] constexpr std::uint64_t word_index() const noexcept {
            return word_index_;
        }

        [[nodiscard]] constexpr std::uint64_t bit_shift() const noexcept {
            return bit_shift_;
        }

        [[nodiscard]] constexpr std::uint64_t word_count() const noexcept {
            return word_count_;
        }

    private:
        std::uint64_t word_index_;
        std::uint64_t bit_shift_;
        std::uint64_t word_count_;
    };
}