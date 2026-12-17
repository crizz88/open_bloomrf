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

#include "open_bloomrf/storage/serializable.hpp"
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

    // --- Service-Mode: Metadata (RAM) separated from BitArray (mmap) ---
    [[nodiscard]] std::vector<std::uint8_t> serialize_metadata() const {
        const auto tree_bytes = tree_.serialize();
        constexpr std::size_t kMetaHeaderSize = 32;
        std::vector<std::uint8_t> out(kMetaHeaderSize + tree_bytes.size(), 0);

        std::memcpy(out.data(), "OBRM", 4);
        const std::uint16_t version = 1;
        std::memcpy(out.data() + 4, &version, sizeof(version));
        out[6] = Encoder::is_string_encoder ? 1 : 0;
        out[7] = encoder_.hashed_levels();
        out[8] = domain_.strict_bounds ? 1 : 0;

        std::memcpy(out.data() + 16, &domain_.min_key, sizeof(domain_.min_key));
        std::memcpy(out.data() + 24, &domain_.max_key, sizeof(domain_.max_key));
        std::memcpy(out.data() + kMetaHeaderSize, tree_bytes.data(), tree_bytes.size());
        return out;
    }

    [[nodiscard]] static BloomRF from_metadata_and_mmap(
        std::span<const std::uint8_t> meta_buf,
        std::span<const std::uint8_t> bit_array_mmap)
    {
        auto [tree, domain, enc] = parse_metadata(meta_buf);
        auto storage = BitArray::from_mmap(bit_array_mmap);
        return BloomRF(std::move(tree), std::move(storage), domain, std::move(enc));
    }

    // --- All-in-One-Container (MmapDeserializable<BloomRF<Encoder>>) ---

    [[nodiscard]] std::vector<std::uint8_t> serialize() const {
        const auto meta = serialize_metadata();
        const auto bits = storage_.serialize();

        // Payload-Start: 64-Byte-Cacheline aligned (Zero-Copy from_mmap)
        constexpr std::size_t kContainerHeaderSize = 16;
        const std::size_t raw_prefix = kContainerHeaderSize + meta.size();
        const std::size_t aligned_payload_offset = (raw_prefix + 63) & ~std::size_t{63};

        std::vector<std::uint8_t> out(aligned_payload_offset + bits.size(), 0);
        std::memcpy(out.data(), "OBRF", 4);
        const std::uint16_t version = 1;
        const auto meta_len = static_cast<std::uint32_t>(meta.size());
        const auto payload_off = static_cast<std::uint32_t>(aligned_payload_offset);

        std::memcpy(out.data() + 4,  &version, sizeof(version));
        std::memcpy(out.data() + 8,  &meta_len, sizeof(meta_len));
        std::memcpy(out.data() + 12, &payload_off, sizeof(payload_off));
        std::memcpy(out.data() + kContainerHeaderSize, meta.data(), meta.size());
        std::memcpy(out.data() + aligned_payload_offset, bits.data(), bits.size());
        return out;
    }

    [[nodiscard]] static BloomRF deserialize(std::span<const std::uint8_t> buf) {
        const auto [meta_span, bits_span] = split_container(buf);
        auto [tree, domain, enc] = parse_metadata(meta_span);
        auto storage = BitArray::deserialize(bits_span);
        return BloomRF(std::move(tree), std::move(storage), domain, std::move(enc));
    }

    [[nodiscard]] static BloomRF from_mmap(std::span<const std::uint8_t> buf) {
        const auto [meta_span, bits_span] = split_container(buf);
        return from_metadata_and_mmap(meta_span, bits_span);
    }

private:
    BloomRF(DyadicTraceTree tree, BitArray storage, configurator::KeyDomain domain, Encoder enc)
        : tree_(std::move(tree))
        , storage_(std::move(storage))
        , accessor_(tree_)
        , domain_(domain)
        , encoder_(std::move(enc))
    {}

    static std::pair<std::span<const std::uint8_t>, std::span<const std::uint8_t>>
    split_container(std::span<const std::uint8_t> buf) {
        constexpr std::size_t kContainerHeaderSize = 16;
        if (buf.size() < kContainerHeaderSize || std::memcmp(buf.data(), "OBRF", 4) != 0) {
            throw std::invalid_argument("Invalid open_bloomrf container header.");
        }
        std::uint16_t version = 0;
        std::uint32_t meta_len = 0, payload_off = 0;
        std::memcpy(&version,     buf.data() + 4,  sizeof(version));
        std::memcpy(&meta_len,    buf.data() + 8,  sizeof(meta_len));
        std::memcpy(&payload_off, buf.data() + 12, sizeof(payload_off));

        if (version != 1 || payload_off < kContainerHeaderSize + meta_len || buf.size() <= payload_off) {
            throw std::invalid_argument("Corrupted or unsupported open_bloomrf container.");
        }
        return {buf.subspan(kContainerHeaderSize, meta_len), buf.subspan(payload_off)};
    }

    static std::tuple<DyadicTraceTree, configurator::KeyDomain, Encoder>
    parse_metadata(std::span<const std::uint8_t> meta_buf) {
        constexpr std::size_t kMetaHeaderSize = 32;
        if (meta_buf.size() < kMetaHeaderSize || std::memcmp(meta_buf.data(), "OBRM", 4) != 0) {
            throw std::invalid_argument("Invalid open_bloomrf metadata header.");
        }
        std::uint16_t version = 0;
        std::memcpy(&version, meta_buf.data() + 4, sizeof(version));
        if (version != 1) {
            throw std::invalid_argument("Unsupported open_bloomrf metadata version.");
        }
        const bool is_str = (meta_buf[6] == 1);
        if (is_str != Encoder::is_string_encoder) {
            throw std::invalid_argument("Encoder type mismatch during deserialization.");
        }

        configurator::KeyDomain domain{};
        domain.strict_bounds = (meta_buf[8] != 0);
        std::memcpy(&domain.min_key, meta_buf.data() + 16, sizeof(domain.min_key));
        std::memcpy(&domain.max_key, meta_buf.data() + 24, sizeof(domain.max_key));

        auto tree = DyadicTraceTree::deserialize(meta_buf.subspan(kMetaHeaderSize));
        Encoder enc = [&] {
            if constexpr (Encoder::is_string_encoder) return Encoder(meta_buf[7]);
            else return Encoder{};
        }();
        return {std::move(tree), domain, std::move(enc)};
    }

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

    static_assert(MmapDeserializable<NumericBloomRF>);
    static_assert(MmapDeserializable<StringBloomRF>);

}
