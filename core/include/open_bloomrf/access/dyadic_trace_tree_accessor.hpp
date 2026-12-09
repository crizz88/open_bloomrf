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
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"
#include "open_bloomrf/storage/bit_array.hpp"

namespace bloomrf {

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
                prefix_shift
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

#pragma omp simd
        for (std::size_t i = 0; i < n_probes_; ++i) {
            prefetch_block<true>(storage, probes[i].block_index);
        }
#pragma omp simd
        for (std::size_t i = 0; i < n_probes_; ++i) {
            apply_probe<false>(storage, probes[i]);
        }
    }

    void insert_concurrent(EncodedKey key, BitArray& storage) const noexcept {
        const auto probes = build_deterministic_probes(key.key(), n_probes_);

#pragma omp simd
        for (std::size_t i = 0; i < n_probes_; ++i) {
            prefetch_block<true>(storage, probes[i].block_index);
        }
#pragma omp simd
        for (std::size_t i = 0; i < n_probes_; ++i) {
            apply_probe<true>(storage, probes[i]);
        }
    }

    [[nodiscard]] bool contains(EncodedKey key, const BitArray& storage) const noexcept {
        const auto probes = build_deterministic_probes(key.key(), n_probes_);

#pragma omp simd
        for (std::size_t i = 0; i < n_probes_; ++i) {
            prefetch_block<false>(storage, probes[i].block_index);
        }

        bool all_hit = true;
#pragma omp simd
        for (std::size_t i = 0; i < n_probes_; ++i) {
            all_hit &= check_probe(storage, probes[i]);
        }
        return all_hit;
    }

    [[nodiscard]] bool contains_range(
        EncodedKey lkey_enc,
        EncodedKey rkey_enc,
        const BitArray& storage) const noexcept {
        const std::uint64_t lkey = lkey_enc.key();
        const std::uint64_t rkey = rkey_enc.key();
        assert(lkey <= rkey);

        const auto diff_level = static_cast<std::uint8_t>(std::bit_width(lkey ^ rkey));

//phase1:
        std::uint8_t split_layer = 0;
        std::uint8_t shared_probes = 0;
        std::uint8_t range_mask_probes = 0;
        while (split_layer < n_layers_ && layers_[split_layer].base_level >= diff_level) {
            shared_probes += layers_[split_layer].probe_count;
            ++split_layer;
        }
        if (split_layer < n_layers_ && diff_level <= layers_[split_layer].sibling_level) {
            range_mask_probes += layers_[split_layer].probe_count;
            ++split_layer;
        }
        const std::uint8_t total_phase1_probes = shared_probes + range_mask_probes;
        if (total_phase1_probes > 0) {
            const auto probes = build_deterministic_probes(
                lkey,
                shared_probes,
                rkey,
                range_mask_probes);


#pragma omp simd
            for (std::uint8_t i = 0; i < total_phase1_probes; ++i) {
                prefetch_block<false>(storage, probes[i].block_index);
            }

            bool all_hit = true;
#pragma omp simd
            for (std::uint8_t i = 0; i < shared_probes; ++i) {
                all_hit &= check_probe(storage, probes[i]);
            }
            if (!all_hit) {
                return false;
            }
            if (range_mask_probes > 0) {
                TraceMask survivor_mask(accessors_[shared_probes].normalize_mask(
                    probes[shared_probes].mask,
                    probes[shared_probes].subword));
                for (std::uint8_t i = shared_probes; i < total_phase1_probes; ++i) {
                    survivor_mask &= accessors_[i].normalize_mask(
                        check_range_probe(storage, probes[i]),
                        probes[i].subword);
                }
                if (survivor_mask.popcount() == 0) {
                    return false;
                }
                //...else fill probes ...
            }

        }

        if (split_layer == n_layers_) {
            return true;
        }
//phase2: tbd
        return true;
    }


private:

    struct LayerSpan {
        std::uint8_t  first_probe{0};   // Start-Index in accessors_ / seeds_
        std::uint8_t  probe_count{0};   // .hash_functions()
        std::uint8_t  base_level{0};    // .base_level()
        std::uint8_t  top_level{0};     // .base_level() + .levels_handled()
        std::uint8_t  sibling_level{0}; // .base_level() + .levels_in_tree()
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

    void compute_hashes(
        std::uint64_t key,
        std::span<std::uint64_t, kMaxInlineProbes> out,
        uint8_t n_probes) const noexcept {
#pragma omp simd
        for (std::size_t i = 0; i < n_probes; ++i) {
            const std::uint64_t prefix = key >> prefix_shifts_[i];
            std::uint64_t h = prefix ^ seeds_[i];
            h ^= h >> 33;
            h *= 0xff51afd7ed558ccdULL;
            h ^= h >> 33;
            out[i] = prefix ^ ((h ^ prefix) & hash_mix_masks_[i]);
        }
    }

    template <bool kForWrite>
    static void prefetch_block(const BitArray& storage, std::size_t block_index) noexcept {
#if defined(__GNUC__) || defined(__clang__)
        __builtin_prefetch(&storage.block(block_index), kForWrite ? 1 : 0, 1);
#else
        (void)storage;
        (void)block_index;
#endif
    }

    template <bool kConcurrent>
    static void apply_probe(BitArray& storage, const TraceProbe& p) noexcept {
        auto& block = storage.block(p.block_index);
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
        const auto& block = storage.block(p.block_index);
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
        const auto& block = storage.block(p.block_index);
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
