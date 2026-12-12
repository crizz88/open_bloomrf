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

#include <open_bloomrf/access/trace_mask.hpp>
#include <open_bloomrf/access/trace_mask_strategy.hpp>
#include <open_bloomrf/dyadic/trace_level.hpp>

namespace open_bloomrf {

    class PiecewiseMonotoneTraceMaskStrategy final : public TraceMaskStrategy {
    public:
        static const PiecewiseMonotoneTraceMaskStrategy& default_instance() noexcept {
            static constexpr PiecewiseMonotoneTraceMaskStrategy instance{};
            return instance;
        }

        [[nodiscard]] TraceMask mask_for(
            std::uint64_t key,
            std::uint8_t subword,
            const TraceLevel& level) const noexcept override {
            const auto width = level.width();
            const auto h_sub = level.subkey_helper();

            assert(subword < (width > 64 ? 512 : 64) / width);

            return point_from_bit_index((key & h_sub) + subword * width, width);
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
                return point_from_bit_index((lkey & h_sub) + subword * width, width);

            return range_from_bit_index((lkey & h_sub) + subword * width,
                (rkey & h_sub) + subword * width, width);
        }

        [[nodiscard]] TraceMask normalize(
            TraceMask mask,
            std::uint8_t subword,
            const TraceLevel &level) const noexcept override {

            return shift_to_first_offset(mask, subword, level);
        }

    };

} // namespace bloomrf