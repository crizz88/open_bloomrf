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

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <utility>

#include "open_bloomrf/access/dyadic_trace_tree_accessor.hpp"
#include "open_bloomrf/access/encoded_key.hpp"
#include "open_bloomrf/configurator/planner.hpp"
#include "open_bloomrf/storage/bit_array.hpp"

namespace open_bloomrf {
    template <typename Encoder = DefaultKeyEncoder>
    class BloomRF {
    public:
        static BloomRF create(const configurator::WorkloadProfile& workload) {
            return from_plan(configurator::DttPlanner::plan(workload));
        }

        static BloomRF create_from_sample(
            std::span<const EncodedKey> sample,
            configurator::WorkloadProfile workload = {})
        {
            return from_plan(configurator::DttPlanner::plan_from_sample(sample, workload));
        }

        static BloomRF from_plan(configurator::PlanResult plan) {
            const std::uint8_t bottom_h = plan.tree.levels().empty()
                ? 0
                : plan.tree.levels().back().levels_handled();
            if constexpr (Encoder::is_string_encoder) {
                return BloomRF(std::move(plan.tree), plan.storage_bytes, plan.domain, Encoder(bottom_h));
            } else {
                return BloomRF(std::move(plan.tree), plan.storage_bytes, plan.domain, Encoder{});
            }
        }

        template <typename K>
        void insert(const K& key) noexcept {
            accessor_.insert(encoder_.encode(key), storage_);
        }

        template <typename K>
        void insert_atomic(const K& key) noexcept {
            accessor_.insert_concurrent(encoder_.encode(key), storage_);
        }

        template <typename K>
        [[nodiscard]] bool contains(const K& key) const noexcept {
            const EncodedKey ek = encoder_.encode(key);
            if (domain_.strict_bounds &&
                (ek.key() < domain_.min_key || ek.key() > domain_.max_key)) {
                return false;
            }
            return accessor_.contains(ek, storage_);
        }

        template <RangeQueryPolicy Policy = RangeQueryPolicy::Lazy, typename K>
        [[nodiscard]] bool contains_range(const K& lo_raw, const K& hi_raw) const noexcept {
            const EncodedKey lkey = encoder_.encode(lo_raw);
            const EncodedKey rkey = encoder_.encode(hi_raw);
            if (domain_.strict_bounds &&
                (rkey.key() < domain_.min_key || lkey.key() > domain_.max_key)) {
                return false;
            }
            const auto lo = EncodedKey(std::max(lkey.key(), domain_.min_key));
            const auto hi = EncodedKey(std::min(rkey.key(), domain_.max_key));
            return accessor_.contains_range<Policy>(lo, hi, storage_, encoder_.hashed_levels());
        }

        [[nodiscard]] const DyadicTraceTree& tree() const noexcept { return tree_; }
        [[nodiscard]] const BitArray& storage() const noexcept { return storage_; }
        [[nodiscard]] const configurator::KeyDomain& domain() const noexcept { return domain_; }
        [[nodiscard]] std::size_t memory_bytes() const noexcept { return storage_.size_bytes(); }

    private:
        BloomRF(DyadicTraceTree tree, std::size_t bytes, configurator::KeyDomain domain, Encoder enc)
            : tree_(std::move(tree))
            , storage_((bytes + CachelineBlock::kBytes - 1) / CachelineBlock::kBytes)
            , accessor_(tree_)
            , domain_(domain)
            , encoder_(std::move(enc))
        {}

        DyadicTraceTree tree_;
        BitArray storage_;
        DyadicTraceTreeAccessor accessor_;
        configurator::KeyDomain domain_;
        [[no_unique_address]] Encoder encoder_;
    };

    using NumericBloomRF = BloomRF<DefaultKeyEncoder>;
    using StringBloomRF  = BloomRF<StringKeyEncoder>;

}
