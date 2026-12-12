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
#include "open_bloomrf/access/trace_mask.hpp"
#include "open_bloomrf/dyadic/trace_level.hpp"

namespace open_bloomrf {

struct TraceProbe {
    std::size_t     block_index{0}; // Target-CacheLineBlock im BitArray
    std::uint8_t    word_index{0};  // Word-Index in CacheLineBlock [0..7]  (word access only)
    std::uint8_t    subword{0};     // Subword within the TraceMask
    TraceMask       mask{std::uint64_t{0}};
};



class TraceAccessor {
public:
    constexpr TraceAccessor() noexcept :
    base_block_index_{0},
    slot_count_{0},
    layer_{1, 1},
    strategy_{&PiecewiseMonotoneTraceMaskStrategy::default_instance()}
    {}

    constexpr TraceAccessor(
        std::size_t base_block_index,
        std::size_t slot_count,
        TraceLevel layer,
        const TraceMaskStrategy& strategy = PiecewiseMonotoneTraceMaskStrategy::default_instance()) noexcept
        : base_block_index_{base_block_index}
        , slot_count_{slot_count}
        , layer_{layer}
        , strategy_{&strategy}
    {}

    [[nodiscard]] TraceProbe probe(
        std::uint64_t key_prefix,
        std::uint64_t hash) const noexcept
    {
        const std::size_t slot = hash % slot_count_;

        const auto slots_per_word = static_cast<std::uint8_t>((layer_.width() > 64 ? 512 : 64) / layer_.width());
        const std::size_t total_word = slot / slots_per_word;
        const auto subword = static_cast<std::uint8_t>(slot % slots_per_word);

        if (layer_.width() <= 64) {
            return {
                .block_index = base_block_index_ + (total_word >> 3),
                .word_index  = static_cast<std::uint8_t>(total_word & 7),
                .subword     = subword,
                .mask        = strategy_->mask_for(key_prefix, subword, layer_)
            };
        }
        return {
            .block_index = base_block_index_ + total_word,
            .word_index  = 0,
            .subword     = subword,
            .mask        = strategy_->mask_for(key_prefix, subword, layer_)
        };
    }

    [[nodiscard]] TraceProbe probe(
        std::uint64_t l_prefix,
        std::uint64_t r_prefix,
        std::uint64_t hash) const noexcept
    {
        const std::size_t slot = hash % slot_count_;

        const auto slots_per_word = static_cast<std::uint8_t>((layer_.width() > 64 ? 512 : 64) / layer_.width());
        const std::size_t total_word = slot / slots_per_word;
        const auto subword = static_cast<std::uint8_t>(slot % slots_per_word);

        if (layer_.width() <= 64) {
            return {
                .block_index = base_block_index_ + (total_word >> 3),
                .word_index  = static_cast<std::uint8_t>(total_word & 7),
                .subword     = subword,
                .mask        = strategy_->mask_for(l_prefix, r_prefix, subword, layer_)
            };
        }

        return {
            .block_index = base_block_index_ + total_word,
            .word_index  = 0,
            .subword     = subword,
            .mask        = strategy_->mask_for(l_prefix, r_prefix, subword, layer_)
        };
    }

    [[nodiscard]] TraceMask normalize_mask(
        TraceMask mask, std::uint8_t subword) const noexcept {
        return strategy_->normalize(mask, subword, layer_);
    }

private:
    std::size_t base_block_index_;
    std::size_t slot_count_;
    TraceLevel layer_;
    const TraceMaskStrategy* strategy_;
};

} // namespace bloomrf
