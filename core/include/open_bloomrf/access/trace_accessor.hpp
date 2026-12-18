//
// Created by crizz on 16.11.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */


#pragma once

#include <cstddef>
#include <cstdint>

#include "open_bloomrf/access/piecewise_monotone_trace_mask_strategy.hpp"
#include "open_bloomrf/access/reverse_piecewise_monotone_mask_strategy.hpp"
#include "open_bloomrf/access/trace_mask.hpp"
#include "open_bloomrf/dyadic/trace_level.hpp"

namespace open_bloomrf {

struct TraceProbe {
    std::size_t     block_index; // Target-CacheLineBlock im BitArray
    std::uint8_t    word_index;  // Word-Index in CacheLineBlock [0..7]  (word access only)
    std::uint8_t    subword;     // Subword within the TraceMask
    TraceMask       mask;
};

class TraceAccessor {
public:
    constexpr TraceAccessor() noexcept
        : base_block_index_{0}
        , slot_count_{0}
        , layer_{1, 1}
        , reverse_{false}
        , subword_shift_{0}
        , subword_mask_{0}
    {}

    constexpr TraceAccessor(
        std::size_t base_block_index,
        std::size_t slot_count,
        TraceLevel layer,
        bool reverse = false) noexcept
        : base_block_index_{base_block_index}
        , slot_count_{slot_count}
        , layer_{layer}
        , reverse_{reverse}
        , subword_shift_{compute_shift(layer.width())}
        , subword_mask_{compute_sw_mask(layer.width())}
    {}

    [[nodiscard]] constexpr TraceProbe probe(
        std::uint64_t key_prefix,
        std::uint64_t hash) const noexcept
    {
        const std::size_t slot = compute_slot(hash);

        const std::size_t total_word = slot >> subword_shift_;
        const auto subword = static_cast<std::uint8_t>(slot & subword_mask_);

        const TraceMask mask = reverse_
            ? ReversePiecewiseMonotoneTraceMaskStrategy::mask_for(key_prefix, subword, layer_)
            : PiecewiseMonotoneTraceMaskStrategy::mask_for(key_prefix, subword, layer_);

        if (layer_.width() <= 64) {
            return {
                .block_index = base_block_index_ + (total_word >> 3),
                .word_index  = static_cast<std::uint8_t>(total_word & 7),
                .subword     = subword,
                .mask        = mask
            };
        }
        return {
            .block_index = base_block_index_ + total_word,
            .word_index  = 0,
            .subword     = subword,
            .mask        = mask
        };
    }

    [[nodiscard]] constexpr TraceProbe probe(
        std::uint64_t l_prefix,
        std::uint64_t r_prefix,
        std::uint64_t hash) const noexcept
    {
        const std::size_t slot = compute_slot(hash);

        const std::size_t total_word = slot >> subword_shift_;
        const auto subword = static_cast<std::uint8_t>(slot & subword_mask_);

        const TraceMask mask = reverse_
            ? ReversePiecewiseMonotoneTraceMaskStrategy::mask_for(l_prefix, r_prefix, subword, layer_)
            : PiecewiseMonotoneTraceMaskStrategy::mask_for(l_prefix, r_prefix, subword, layer_);

        if (layer_.width() <= 64) {
            return {
                .block_index = base_block_index_ + (total_word >> 3),
                .word_index  = static_cast<std::uint8_t>(total_word & 7),
                .subword     = subword,
                .mask        = mask
            };
        }

        return {
            .block_index = base_block_index_ + total_word,
            .word_index  = 0,
            .subword     = subword,
            .mask        = mask
        };
    }

    [[nodiscard]] constexpr TraceMask normalize_mask(
        TraceMask mask, std::uint8_t subword) const noexcept
    {
        return reverse_
            ? ReversePiecewiseMonotoneTraceMaskStrategy::normalize(mask, subword, layer_)
            : PiecewiseMonotoneTraceMaskStrategy::normalize(mask, subword, layer_);
    }

private:

    [[nodiscard]] constexpr std::size_t compute_slot(std::uint64_t hash) const noexcept {
        if (layer_.is_exact())[[unlikely]]
            return hash & (slot_count_ - 1);
#if defined(__SIZEOF_INT128__)
        __extension__ using u128 = unsigned __int128;
        return static_cast<std::size_t>((static_cast<u128>(hash) * slot_count_) >> 64);
#else
        return hash % slot_count_;
#endif
    }

    [[nodiscard]] static constexpr std::uint8_t compute_shift(std::uint16_t width) noexcept {
        return std::countr_zero(static_cast<unsigned>((width > 64 ? 512 : 64) / width));
    }

    [[nodiscard]] static constexpr std::uint8_t compute_sw_mask(std::uint16_t width) noexcept {
        return ((width > 64 ? 512 : 64) / width) - 1;
    }

    std::size_t base_block_index_;
    std::size_t slot_count_;
    TraceLevel layer_;
    bool reverse_;
    std::uint8_t subword_shift_;
    std::uint8_t subword_mask_;

};

}