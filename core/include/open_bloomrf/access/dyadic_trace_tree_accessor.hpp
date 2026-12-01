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
#include <vector>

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
            const auto prefix_shift = layer.base_level() + layer.levels_handled();
            for (int j = layer.hash_functions(); j > 0 ; --j, ++n_probes) {
                const std::size_t idx = n_probes;
                assert(idx < kMaxInlineProbes);
                seeds_[idx] = seed_for(i,j);
                prefix_shifts_[idx] = prefix_shift;
                key_shifts_[idx] = layer.base_level();
                hash_mix_masks_[idx] = layer.is_exact() ? std::uint64_t{0} : ~std::uint64_t{0};
                std::construct_at(&accessors_[idx], base_block, slot_count, layer);
            }
        }
        assert(n_probes <= kMaxInlineProbes);
    }

    void insert(EncodedKey key, BitArray& storage) const noexcept {
        const auto probes = build_point_probes(key.key());

        for (std::size_t i = 0; i < n_probes; ++i) {
            prefetch_block<true>(storage, probes[i].block_index);
        }
        for (std::size_t i = 0; i < n_probes; ++i) {
            apply_probe<false>(storage, probes[i]);
        }
    }

    void insert_concurrent(EncodedKey key, BitArray& storage) const noexcept {
        const auto probes = build_point_probes(key.key());

        for (std::size_t i = 0; i < n_probes; ++i) {
            prefetch_block<true>(storage, probes[i].block_index);
        }
        for (std::size_t i = 0; i < n_probes; ++i) {
            apply_probe<true>(storage, probes[i]);
        }
    }

    [[nodiscard]] bool contains(EncodedKey key, const BitArray& storage) const noexcept {
        const auto probes = build_point_probes(key.key());

        for (std::size_t i = 0; i < n_probes; ++i) {
            prefetch_block<false>(storage, probes[i].block_index);
        }

        bool all_hit = true;
        for (std::size_t i = 0; i < n_probes; ++i) {
            all_hit &= check_probe(storage, probes[i]);
        }
        return all_hit;
    }

private:
    using ProbeBatch = std::array<TraceProbe, kMaxInlineProbes>;

    [[nodiscard]] ProbeBatch build_point_probes(std::uint64_t key) const noexcept {
        ProbeBatch probes{};

        std::array<std::uint64_t, kMaxInlineProbes> hashes{};
        compute_hashes(key, hashes);

#pragma omp simd
        for (std::size_t i = 0; i < n_probes; ++i) {
            probes[i] = accessors_[i].probe(key>>key_shifts_[i], hashes[i]);
        }

        return probes;
    }

    alignas(64) std::array<std::uint64_t, kMaxInlineProbes> seeds_{};
    alignas(64) std::array<std::uint16_t, kMaxInlineProbes> prefix_shifts_{};
    alignas(64) std::array<std::uint16_t, kMaxInlineProbes> key_shifts_{};
    alignas(64) std::array<std::uint64_t, kMaxInlineProbes> hash_mix_masks_{};
    alignas(64) std::array<TraceAccessor, kMaxInlineProbes> accessors_{};
    std::uint64_t n_probes = 0;

    [[nodiscard]] static constexpr std::uint64_t seed_for(
    std::size_t layer_idx,
    std::size_t replicate_idx) noexcept
    {
        std::uint64_t z = (layer_idx * 0x9e3779b97f4a7c15ULL) ^ (replicate_idx + 1);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    void compute_hashes(std::uint64_t key, std::span<std::uint64_t, kMaxInlineProbes> out) const noexcept {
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
};

} // namespace bloomrf
