//
// Created by crizz on 30.11.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */


#pragma once

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <type_traits>

#include "open_bloomrf/access/encoded_key.hpp"
#include "open_bloomrf/access/trace_accessor.hpp"
#include "open_bloomrf/dyadic/decomposer.hpp"
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"
#include "open_bloomrf/storage/bit_array.hpp"

namespace open_bloomrf {

class DyadicTraceTreeAccessor {
public:
    static constexpr std::size_t kMaxInlineProbes = 32;

    explicit DyadicTraceTreeAccessor(const DyadicTraceTree& dtt) {
        for (const auto& [i, layer] : dtt.levels() | std::views::enumerate) {
            const auto& region = dtt.region_for(i);
            const auto base_block = region.byte_offset() / 64;
            const auto slot_count = region.byte_length() * 8 / layer.width();
            const auto prefix_shift = static_cast<std::uint8_t>(layer.base_level() + layer.levels_in_tree());
            layers_[i] = {
                n_probes_,
                layer.hash_functions(),
                layer.base_level(),
                static_cast<std::uint8_t>(layer.base_level() + layer.levels_handled()),
                prefix_shift,
                layer
            };
            for (int j = layer.hash_functions(); j > 0 ; --j, ++n_probes_) {
                const std::size_t idx = n_probes_;
                assert(idx < kMaxInlineProbes);
                seeds_[idx] = seed_for(i,j);
                prefix_shifts_[idx] = prefix_shift;
                key_shifts_[idx] = layer.base_level();
                hash_mix_masks_[idx] = layer.is_exact() ? std::uint64_t{0} : ~std::uint64_t{0};
                accessors_[idx] = {base_block, slot_count, layer};
            }
        }

        assert(n_probes_ <= kMaxInlineProbes);
        assert(dtt.levels().size() <= kMaxInlineProbes);
        n_layers_ = dtt.levels().size();
    }

    void insert(EncodedKey key, BitArray& storage) const noexcept {
        const auto probes = build_deterministic_probes(key.key(), n_probes_);

        for (std::size_t i = 0; i < n_probes_; ++i) {
            prefetch_block<true>(storage, probes[i].block_index);
        }

        for (std::size_t i = 0; i < n_probes_; ++i) {
            apply_probe<false>(storage, probes[i]);
        }
    }

    void insert_concurrent(EncodedKey key, BitArray& storage) const noexcept {
        const auto probes = build_deterministic_probes(key.key(), n_probes_);

        for (std::size_t i = 0; i < n_probes_; ++i) {
            prefetch_block<true>(storage, probes[i].block_index);
        }

        for (std::size_t i = 0; i < n_probes_; ++i) {
            apply_probe<true>(storage, probes[i]);
        }
    }

    [[nodiscard]] bool contains(EncodedKey key, const BitArray& storage) const noexcept {
        const auto probes = build_deterministic_probes(key.key(), n_probes_);

        for (std::size_t i = 0; i < n_probes_; ++i) {
            prefetch_block<false>(storage, probes[i].block_index);
        }

        bool all_hit = true;
        for (std::size_t i = 0; i < n_probes_; ++i) {
            all_hit &= check_probe(storage, probes[i]);
        }
        return all_hit;
    }

  template <RangeQueryPolicy Policy = RangeQueryPolicy::Lazy>
    [[nodiscard]] bool contains_range(
        EncodedKey lkey_enc,
        EncodedKey rkey_enc,
        const BitArray& storage,
        size_t min_ordered_level = 0) const noexcept
    {
        const std::uint64_t lkey = lkey_enc.key();
        const std::uint64_t rkey = rkey_enc.key();
        assert(lkey >> min_ordered_level <= rkey >> min_ordered_level);

        const auto diff_level = std::max<std::uint8_t>(
            static_cast<std::uint8_t>(std::bit_width(lkey ^ rkey)),
            min_ordered_level + 1);

        // ---------------------------------------------------------------------
        // Phase 1: Common Prefix -Fast-Path (Point-Probes + Split-Layer)
        // ---------------------------------------------------------------------
        std::uint8_t split_layer = 0;
        std::uint8_t shared_probes = 0;
        std::uint8_t range_mask_probes = 0;

        while (split_layer < n_layers_ && layers_[split_layer].base_level >= diff_level) {
            shared_probes += layers_[split_layer].probe_count;
            ++split_layer;
        }
        if (split_layer < n_layers_ && diff_level <= layers_[split_layer].sibling_level) {
            range_mask_probes = layers_[split_layer].probe_count;
            ++split_layer;
        }

        struct ActiveParent {
            DyadicSplitInterval interval{};
            TraceMask           survivor_mask{0ULL};
            std::uint8_t        layer_idx{0};
        };

        std::array<ActiveParent, 4> active_parents{};
        std::size_t active_parent_count = 0;

        const std::uint8_t total_phase1_probes = shared_probes + range_mask_probes;
        if (total_phase1_probes > 0) {
            const auto probes = build_deterministic_probes(
                lkey, shared_probes, rkey, range_mask_probes);

            for (std::uint8_t i = 0; i < total_phase1_probes; ++i) {
                prefetch_block<false>(storage, probes[i].block_index);
            }

            bool all_hit = true;
            for (std::uint8_t i = 0; i < shared_probes; ++i) {
                all_hit &= check_probe(storage, probes[i]);
            }
            if (!all_hit) {
                return false;
            }

            if (range_mask_probes > 0) {
                TraceMask survivor_mask = accessors_[shared_probes].normalize_mask(
                    probes[shared_probes].mask,
                    probes[shared_probes].subword);

                for (std::uint8_t i = shared_probes; i < total_phase1_probes; ++i) {
                    survivor_mask &= accessors_[i].normalize_mask(
                        check_range_probe(storage, probes[i]),
                        probes[i].subword);
                }

                if (survivor_mask.popcount() == 0) {
                    return false;
                }

                const std::uint8_t parent_li = split_layer - 1;
                active_parents[active_parent_count++] = {
                    .interval = {
                        .l_sub     = lkey >> layers_[parent_li].base_level,
                        .r_sub     = rkey >> layers_[parent_li].base_level,
                        .seek_deep = true
                    },
                    .survivor_mask = survivor_mask,
                    .layer_idx     = parent_li
                };
            }
        }

        if (split_layer == n_layers_) {
            return true;
        }

        // ---------------------------------------------------------------------
        // Phase 2: Top-Down dyadic decomposition beginning with `split_layer`
        // ---------------------------------------------------------------------
        struct PendingCheck {
            DyadicSplitInterval interval{};
            std::uint8_t        first_probe{0};
            std::uint8_t        probe_count{0};
        };

        for (std::uint8_t li = split_layer; li < n_layers_; ++li) {
            const auto& child_span = layers_[li];

            if (child_span.base_level < min_ordered_level) return true;

            ProbeBatch batch_probes{};
            std::uint8_t batch_probe_count = 0;

            std::array<PendingCheck, 16> pending{};
            std::size_t pending_count = 0;

            auto enqueue_child = [&](DyadicSplitInterval iv) -> bool {
                if (batch_probe_count + child_span.probe_count > kMaxInlineProbes ||
                    pending_count >= pending.size()) {
                    return true; // Stack-Batch overflow
                }

                const std::uint8_t start = batch_probe_count;
                const std::uint64_t hash_prefix = iv.l_sub >> child_span.level.levels_in_tree();

#pragma omp simd
                for (std::uint8_t k = 0; k < child_span.probe_count; ++k) {
                    const std::size_t acc_idx = child_span.first_probe + k;
                    const std::uint64_t h = hash_from_prefix(hash_prefix, acc_idx);
                    batch_probes[batch_probe_count++] =
                        accessors_[acc_idx].probe(iv.l_sub, iv.r_sub, h);
                }

                pending[pending_count++] = {
                    .interval    = iv,
                    .first_probe = start,
                    .probe_count = child_span.probe_count
                };
                return false;
            };

            if (active_parent_count == 0) {
                // CASE: Top layer doesn't cover the span
                if (DyadicRangeDecomposer::decompose_top_span(
                        lkey, rkey, child_span.level, enqueue_child)) {
                    return true;
                }
            } else {
                for (std::size_t p = 0; p < active_parent_count; ++p) {
                    const auto& parent_span = layers_[active_parents[p].layer_idx];
                    if (DyadicRangeDecomposer::decompose_survivors<Policy>(
                            active_parents[p].survivor_mask,
                            active_parents[p].interval,
                            parent_span.level,
                            child_span.level,
                            lkey, rkey,
                            enqueue_child)) {
                        return true;
                    }
                }
            }

            if (pending_count == 0) {
                return false;
            }

            for (std::uint8_t i = 0; i < batch_probe_count; ++i) {
                prefetch_block<false>(storage, batch_probes[i].block_index);
            }

            std::array<ActiveParent, 4> next_parents{};
            std::size_t next_parent_count = 0;

            for (std::size_t c = 0; c < pending_count; ++c) {
                const auto& item = pending[c];
                const std::size_t base_acc = child_span.first_probe;

                TraceMask item_survivor = accessors_[base_acc].normalize_mask(
                    batch_probes[item.first_probe].mask,
                    batch_probes[item.first_probe].subword);

                for (std::uint8_t k = 0; k < item.probe_count; ++k) {
                    const auto& pr = batch_probes[item.first_probe + k];
                    item_survivor &= accessors_[base_acc + k].normalize_mask(
                        check_range_probe(storage, pr),
                        pr.subword);
                }

                if (item_survivor.popcount() == 0) {
                    continue; // done for this TraceTree + any child
                }

                if (li + 1 == n_layers_ || !item.interval.seek_deep) {
                    return true;
                }

                if (next_parent_count >= next_parents.size()) {
                    return true; // Cutoff
                }

                next_parents[next_parent_count++] = {
                    .interval      = item.interval,
                    .survivor_mask = item_survivor,
                    .layer_idx     = li
                };
            }

            if (next_parent_count == 0) {
                return false;
            }

            active_parents = next_parents;
            active_parent_count = next_parent_count;
        }

        return false;
    }


private:

    struct LayerSpan {
        std::uint8_t  first_probe{0};   // Start-Index in accessors_ / seeds_
        std::uint8_t  probe_count{0};   // .hash_functions()
        std::uint8_t  base_level{0};    // .base_level()
        std::uint8_t  top_level{0};     // .base_level() + .levels_handled()
        std::uint8_t  sibling_level{0}; // .base_level() + .levels_in_tree()
        TraceLevel    level{1,1};
    };

    alignas(64) std::array<std::uint64_t, kMaxInlineProbes> seeds_{};
    alignas(64) std::array<std::uint16_t, kMaxInlineProbes> prefix_shifts_{};
    alignas(64) std::array<std::uint16_t, kMaxInlineProbes> key_shifts_{};
    alignas(64) std::array<std::uint64_t, kMaxInlineProbes> hash_mix_masks_{};
    alignas(64) std::array<TraceAccessor, kMaxInlineProbes> accessors_{};
    std::uint8_t n_probes_{0};
    alignas(64) std::array<LayerSpan, kMaxInlineProbes> layers_{};
    std::uint8_t n_layers_{0};

    using ProbeBatch = std::array<TraceProbe, kMaxInlineProbes>;

    [[nodiscard]] ProbeBatch build_deterministic_probes(std::uint64_t key, std::uint8_t n_probes,
        std::uint64_t rkey = 0, std::uint8_t range_mask_probes = 0) const noexcept {
        ProbeBatch probes{};

        std::array<std::uint64_t, kMaxInlineProbes> hashes{};
        compute_hashes(key, hashes, n_probes + range_mask_probes);

#pragma omp simd
        for (std::size_t i = 0; i < n_probes; ++i) {
            probes[i] = accessors_[i].probe(key>>key_shifts_[i], hashes[i]);
        }
#pragma omp simd
        for (std::size_t i = n_probes; i < n_probes + range_mask_probes; ++i) {
            probes[i] = accessors_[i].probe(key>>key_shifts_[i], rkey>>key_shifts_[i], hashes[i]);
        }

        return probes;
    }



    [[nodiscard]] static constexpr std::uint64_t seed_for(
    std::size_t layer_idx,
    std::size_t replicate_idx) noexcept
    {
        std::uint64_t z = (layer_idx * 0x9e3779b97f4a7c15ULL) ^ (replicate_idx + 1);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    [[nodiscard]] std::uint64_t hash_from_prefix(
        std::uint64_t prefix,
        std::size_t idx) const noexcept
    {
        std::uint64_t h = prefix ^ seeds_[idx];
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdULL;
        h ^= h >> 33;
        return prefix ^ ((h ^ prefix) & hash_mix_masks_[idx]);
    }

    void compute_hashes(
        std::uint64_t key,
        std::span<std::uint64_t, kMaxInlineProbes> out,
        uint8_t n_probes) const noexcept {
#pragma omp simd
        for (std::size_t i = 0; i < n_probes; ++i) {
            const std::uint64_t prefix = key >> prefix_shifts_[i];
            out[i] = hash_from_prefix(prefix,i);
        }
    }

    template <bool kForWrite>
    static void prefetch_block(const BitArray& storage, std::size_t block_index) noexcept {
#if defined(__GNUC__) || defined(__clang__)
        __builtin_prefetch(&storage.block(block_index  * CachelineBlock::kBytes), kForWrite ? 1 : 0, 1);
#else
        (void)storage;
        (void)block_index;
#endif
    }

    template <bool kConcurrent>
    static void apply_probe(BitArray& storage, const TraceProbe& p) noexcept {
        auto& block = storage.block(p.block_index * CachelineBlock::kBytes);
        p.mask.visit([&](const auto& m) noexcept {
            using T = std::decay_t<decltype(m)>;
            if constexpr (std::same_as<T, TraceMask::Word64>) {
                if constexpr (kConcurrent) {
                    block.or_word_concurrent(p.word_index, m);
                } else {
                    block.or_word(p.word_index, m);
                }
            } else {
                if constexpr (kConcurrent) {
                    block.or_block_concurrent(m);
                } else {
                    block.or_block(m);
                }
            }
        });
    }

    [[nodiscard]] static bool check_probe(
        const BitArray& storage,
        const TraceProbe& p) noexcept
    {
        const auto& block = storage.block(p.block_index * CachelineBlock::kBytes);
        return p.mask.visit([&](const auto& m) noexcept -> bool {
            using T = std::decay_t<decltype(m)>;
            if constexpr (std::same_as<T, TraceMask::Word64>) {
                return block.any_word(p.word_index, m);
            } else {
                return block.any_block(m);
            }
        });
    }

    [[nodiscard]] static TraceMask check_range_probe(
    const BitArray& storage,
    const TraceProbe& p) noexcept
    {
        const auto& block = storage.block(p.block_index * CachelineBlock::kBytes);
        return p.mask.visit([&](const auto& m) noexcept -> TraceMask {
            using T = std::decay_t<decltype(m)>;
            if constexpr (std::same_as<T, TraceMask::Word64>) {
                return block.match_mask_word(p.word_index, m);
            } else {
                return block.match_mask_block(m);
            }
        });
    }
};

} // namespace bloomrf
