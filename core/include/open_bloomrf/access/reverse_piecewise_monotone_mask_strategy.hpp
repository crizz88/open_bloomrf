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

namespace bloomrf {

    class ReversePiecewiseMonotoneTraceMaskStrategy final : public TraceMaskStrategy {
    public:
        [[nodiscard]] TraceMask mask_for(
            std::uint64_t key,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept override {
            const auto width = level.width();
            const auto h_sub = level.subkey_helper();

            return from_bit_index(h_sub - (key & h_sub) + subword * width, width);
        }

        [[nodiscard]] TraceMask mask_for(
            std::uint64_t lkey,
            std::uint64_t rkey,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept override {
            return {0};
        }
    };

} // namespace bloomrf