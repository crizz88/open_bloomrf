//
// Created by crizz on 21.10.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstdint>

#include "open_bloomrf/access/trace_mask.hpp"
#include "open_bloomrf/dyadic/trace_level.hpp"

namespace bloomrf {

    enum class RangeQueryPolicy {
        PaperModel, // EDBT'23 Best Paper Policy - matches mathematical model
        Lazy,       // Lazy Policy
        Strict      // Strict Policy
    };

    struct DyadicSplitInterval {
        std::uint64_t l_sub{0};
        std::uint64_t r_sub{0};
        bool          seek_deep{true};
    };

    class DyadicRangeDecomposer {
    public:
        static constexpr std::size_t kTopSpanTraceCutoff = 6;

        // CASE: top layer decomposition
        template <typename Callback>
        static bool decompose_top_span(
            std::uint64_t lkey,
            std::uint64_t rkey,
            const TraceLevel& top_layer,
            Callback&& on_interval) noexcept(noexcept(on_interval(DyadicSplitInterval{})))
        {
            const std::uint8_t base = top_layer.base_level();
            const std::uint64_t subkey_mask = top_layer.subkey_helper();
            const std::uint64_t trace_width = top_layer.width();

            const std::uint64_t l_sub = lkey >> base;
            const std::uint64_t r_sub = rkey >> base;

            const std::uint64_t l_trace_end   = l_sub | subkey_mask;
            const std::uint64_t r_trace_start = r_sub & ~subkey_mask;

            // 1. left hand
            if (on_interval(DyadicSplitInterval{l_sub, l_trace_end, true})) {
                return true;
            }

            // 2. mid
            if (base > 0 && r_trace_start > l_trace_end + 1) {
                const std::uint64_t inner_span = r_trace_start - (l_trace_end + 1);
                if (inner_span > trace_width * kTopSpanTraceCutoff) {
                    return true;
                }
                for (std::uint64_t cur = l_trace_end + 1; cur < r_trace_start; cur += trace_width) {
                    if (on_interval(DyadicSplitInterval{cur, cur | subkey_mask, false})) {
                        return true;
                    }
                }
            }

            // 3. right hand
            if (r_trace_start > l_sub) {
                if (on_interval(DyadicSplitInterval{r_trace_start, r_sub, true})) {
                    return true;
                }
            }
            return false;
        }

        // CASE: DEFAULT -> from normalized survivor mask
        template <RangeQueryPolicy Policy = RangeQueryPolicy::Lazy, typename Callback>
        static bool decompose_survivors(
            const TraceMask& survivor_mask,
            const DyadicSplitInterval& parent_interval,
            const TraceLevel& parent,
            const TraceLevel& child,
            std::uint64_t lkey,
            std::uint64_t rkey,
            Callback&& on_interval) noexcept(noexcept(on_interval(DyadicSplitInterval{}))) {

            const std::size_t pop = survivor_mask.popcount();
            if (pop == 0) {
                return false;
            }
            if (pop >= 3) {
                return true;
            }

            assert(parent.base_level() >= child.base_level());
            const std::uint8_t step       = parent.base_level() - child.base_level();
            const std::uint8_t p_tree     = parent.levels_in_tree();
            const std::uint64_t c_mask    = child.subkey_helper();
            const std::uint64_t c_width   = child.width();
            const std::uint64_t q_l_child = lkey >> child.base_level();
            const std::uint64_t q_r_child = rkey >> child.base_level();

            const std::uint64_t parent_prefix = parent_interval.l_sub >> p_tree;

            std::array<std::uint16_t, 2> bit_positions{};
            std::size_t bit_count = 0;
            if (survivor_mask.word_count() == 1) {
                std::uint64_t bits = survivor_mask.word();
                while (bits != 0 && bit_count < 2) {
                    bit_positions[bit_count++] = static_cast<std::uint16_t>(std::countr_zero(bits));
                    bits &= bits - 1;
                }
            } else {
                const auto words = survivor_mask.words();
                for (std::uint16_t w = 0; w < 8 && bit_count < 2; ++w) {
                    std::uint64_t bits = words[w];
                    while (bits != 0 && bit_count < 2) {
                        bit_positions[bit_count++] =
                            static_cast<std::uint16_t>(w * 64 + std::countr_zero(bits));
                        bits &= bits - 1;
                    }
                }
            }

            for (std::size_t idx = 0; idx < bit_count; ++idx) {
                const std::uint16_t b = bit_positions[idx];
                const std::uint64_t p_node = (parent_prefix << p_tree) | b;
                const std::uint64_t raw_l  = (step >= 64) ? 0ULL : (p_node << step);
                const std::uint64_t raw_r  = raw_l | ((step >= 64) ? ~std::uint64_t{0} : ((std::uint64_t{1} << step) - 1));

                const bool touches_left  = (q_l_child >= raw_l && q_l_child <= raw_r);
                const bool touches_right = (q_r_child >= raw_l && q_r_child <= raw_r);

                if (!touches_left && !touches_right) {
                    if constexpr (Policy == RangeQueryPolicy::PaperModel || Policy == RangeQueryPolicy::Lazy) {
                        return true;
                    } else {
                        const std::uint64_t child_l = raw_l;
                        const std::uint64_t child_r = raw_l | c_mask;
                        if (on_interval(DyadicSplitInterval{child_l, child_r, true})) return true;
                        if (on_interval(DyadicSplitInterval{child_l ^ c_width, child_r ^ c_width, true})) return true;
                    }
                } else {
                    if constexpr (Policy == RangeQueryPolicy::PaperModel) {
                        return true;
                    } else if (touches_left && touches_right) {
                        const std::uint64_t l_end   = q_l_child | c_mask;
                        const std::uint64_t r_start = q_r_child & ~c_mask;

                        if (l_end >= q_r_child) {
                            if (on_interval(DyadicSplitInterval{q_l_child, q_r_child, true})) return true;
                        } else {
                            if (on_interval(DyadicSplitInterval{q_l_child, l_end, true})) return true;
                            if (r_start > l_end + 1) {
                                if constexpr (Policy != RangeQueryPolicy::Strict) {
                                    return true;
                                } else {
                                    for (std::uint64_t cur = l_end + 1; cur < r_start; cur += c_width) {
                                        if (on_interval(DyadicSplitInterval{cur, cur | c_mask, false})) return true;
                                    }
                                }
                            }
                            if (on_interval(DyadicSplitInterval{r_start, q_r_child, true})) return true;
                        }
                    } else {
                        if (touches_left) {
                            const std::uint64_t l_end = q_l_child | c_mask;
                            if (on_interval(DyadicSplitInterval{q_l_child, std::min(l_end, q_r_child), true})) {
                                return true;
                            }
                            if constexpr (Policy == RangeQueryPolicy::Strict) {
                                if ((q_l_child & c_width) == 0 && (l_end + 1) <= q_r_child) {
                                    const std::uint64_t sib_l = (q_l_child & ~c_mask) | c_width;
                                    const std::uint64_t sib_r = std::min(sib_l | c_mask, q_r_child);
                                    if (on_interval(DyadicSplitInterval{sib_l, sib_r, false})) return true;
                                }
                            }
                        }

                        if (touches_right) {
                            const std::uint64_t r_start = q_r_child & ~c_mask;
                            if (on_interval(DyadicSplitInterval{std::max(r_start, q_l_child), q_r_child, true})) {
                                return true;
                            }
                            if constexpr (Policy == RangeQueryPolicy::Strict) {
                                if ((q_r_child & c_width) != 0 && r_start > q_l_child) {
                                    const std::uint64_t sib_r = r_start - 1;
                                    const std::uint64_t sib_l = std::max(sib_r & ~c_mask, q_l_child);
                                    if (on_interval(DyadicSplitInterval{sib_l, sib_r, false})) return true;
                                }
                            }
                        }
                    }
                }
            }

            return false;
        }
    };

}