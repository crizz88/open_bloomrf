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

#include "open_bloomrf/access/dyadic_trace_tree_accessor.hpp"
#include "open_bloomrf/access/trace_accessor.hpp"

#include <gtest/gtest.h>
#include <cstdint>
#include <vector>

namespace open_bloomrf {
    namespace {

        TEST(TraceAccessorTest, SingleWord64ProbeLocationAndMask) {
            // width = 8 -> 8 Slots per 64-Bit-Word, 64 Slots per 512-Bit-Cacheline-Block
            const TraceLevel level(4, 1); // width = 8
            const TraceAccessor accessor(/*base_block_index=*/2, /*slot_count=*/128, level);

            // hash = 75 -> slot = 75 % 128 = 75
            // total_word = 75 / 8 = 9 -> block_offset = 9 >> 3 = 1 -> block_index = 2 + 1 = 3
            // word_index = 9 & 7 = 1, subword = 75 % 8 = 3 (Offset = 3 * 8 = 24)
            // Fast-range slot = 0 -> subword = 0, key_prefix = 5 -> bitshift = 5 + 0 = 5 (32)
            const auto p = accessor.probe(/*key_prefix=*/5, /*hash=*/75);

            EXPECT_EQ(p.block_index, 2);
            EXPECT_EQ(p.word_index, 0);
            EXPECT_EQ(p.mask.word_count(), 1);
            EXPECT_EQ(p.mask.word(), 32ULL);
        }

        TEST(TraceAccessorTest, SubCacheLine128ProbeLocationAndMask) {
            // width = 128 -> 4 Slots pro 512-Bit-Cacheline-Block
            const TraceLevel level(8, 1); // width = 128
            const TraceAccessor accessor(/*base_block_index=*/5, /*slot_count=*/16, level);

            // hash = 11 -> slot = 11 % 16 = 11
            // total_word = 11 / 4 = 2 -> block_index = 5 + 2 = 7
            // subword = 11 % 4 = 3 (Offset = 3 * 128 = 384 -> Word 6 im Block)
            // Fast-range slot = 0 -> subword = 0, key_prefix = 2 -> Bit 2 in Word 0 (Word 6 is 0)
            const auto p = accessor.probe(/*key_prefix=*/2, /*hash=*/11);

            EXPECT_EQ(p.block_index, 5);
            EXPECT_EQ(p.word_index, 0);
            EXPECT_EQ(p.mask.word_count(), 8);
            EXPECT_EQ(p.mask.word(6), std::uint64_t{0});
        }

        TEST(DyadicTraceTreeAccessorTest, InsertAndPointQueryEndToEnd) {

            const auto key1 = EncodedKey(static_cast<std::uint64_t>(42));
            const auto key2 = EncodedKey(static_cast<std::uint64_t>(1337));
            const auto key3 = EncodedKey(static_cast<std::uint64_t>(999'999));

            std::vector<TraceLevel> levels;
            levels.emplace_back(3, 2, 11); // 2 Hashes
            levels.emplace_back(4, 2, 7); // 2 hashes
            levels.emplace_back(7, 1); // 1 hash, 0 base

            const DyadicTraceTree dtt(levels, StorageLayout::flat(4096));
            BitArray storage(4096);
            const DyadicTraceTreeAccessor accessor(dtt);

            // Empty Test
            EXPECT_FALSE(accessor.contains(key1, storage));

            // Keys insert (Single-Threaded & Concurrent)
            accessor.insert(key1, storage);
            accessor.insert(key2, storage);
            accessor.insert_concurrent(key3, storage);

            // Zero False Negatives
            EXPECT_TRUE(accessor.contains(key1, storage));
            EXPECT_TRUE(accessor.contains(key2, storage));
            EXPECT_TRUE(accessor.contains(key3, storage));

            // True Negatives
            EXPECT_FALSE(accessor.contains(EncodedKey(static_cast<uint64_t>(43)), storage));
            EXPECT_FALSE(accessor.contains(EncodedKey(static_cast<uint64_t>(123'456)), storage));
        }

        TEST(DyadicTraceTreeAccessorTest, InsertAndPointQueryComplex) {

            const auto key1 = EncodedKey(static_cast<std::uint64_t>(42));
            const auto key2 = EncodedKey(static_cast<std::uint64_t>(1337));
            const auto key3 = EncodedKey(static_cast<std::uint64_t>(999'999));

            const std::vector<TraceLevel> levels{
                {10, 1, 43, StorageAreaType::Exact},
                {2, 3, 41, StorageAreaType::Mid},
                {2, 2, 39, StorageAreaType::Mid},
                {4, 2, 35, StorageAreaType::Mid},
                {7, 1, 28, StorageAreaType::Mid},
                {7, 1, 21, StorageAreaType::Mid},
                {7, 1, 14, StorageAreaType::Tail},
                {7, 1, 7, StorageAreaType::Tail},
                {7, 1, 0, StorageAreaType::Tail}
            };

            const DyadicTraceTree dtt{
                levels,
                StorageLayout::segmented(1ULL << 19, 1ULL << (21 - 3), 1ULL << 17)
            };

            BitArray storage(1ULL << 19);
            const DyadicTraceTreeAccessor accessor(dtt);

            // Empty Test
            EXPECT_FALSE(accessor.contains(key1, storage));

            // Keys insert (Single-Threaded & Concurrent)
            accessor.insert(key1, storage);
            accessor.insert(key2, storage);
            accessor.insert_concurrent(key3, storage);

            // Zero False Negatives
            EXPECT_TRUE(accessor.contains(key1, storage));
            EXPECT_TRUE(accessor.contains(key2, storage));
            EXPECT_TRUE(accessor.contains(key3, storage));

            // True Negatives
            EXPECT_FALSE(accessor.contains(EncodedKey(static_cast<uint64_t>(43)), storage));
            EXPECT_FALSE(accessor.contains(EncodedKey(static_cast<uint64_t>(123'456)), storage));
        }


        TEST(DyadicTraceTreeAccessorTest, RangeQueryPhase1SharedPrefixAndSplitLayer) {
            std::vector<TraceLevel> levels;
            levels.emplace_back(4, 2, 12);
            levels.emplace_back(4, 2, 8);
            levels.emplace_back(8, 2, 0);

            const DyadicTraceTree dtt(levels, StorageLayout::flat(4096));
            BitArray storage(4096);
            const DyadicTraceTreeAccessor accessor(dtt);
            accessor.insert(EncodedKey(static_cast<std::uint64_t>(42)), storage);
            accessor.insert(EncodedKey(static_cast<std::uint64_t>(500)), storage);

            // 1. degenerated range probe on points
            EXPECT_TRUE(accessor.contains_range(
                EncodedKey(static_cast<std::uint64_t>(42)),
                EncodedKey(static_cast<std::uint64_t>(42)),
                storage));
            EXPECT_FALSE(accessor.contains_range(
                EncodedKey(static_cast<std::uint64_t>(43)),
                EncodedKey(static_cast<std::uint64_t>(43)),
                storage));

            // 2. short range in lowest layer trace with hit
            EXPECT_TRUE(accessor.contains_range(
                EncodedKey(static_cast<std::uint64_t>(40)),
                EncodedKey(static_cast<std::uint64_t>(45)),
                storage));

            // 3. short range in lowest layer trace without hit
            EXPECT_FALSE(accessor.contains_range(
                EncodedKey(static_cast<std::uint64_t>(60)),
                EncodedKey(static_cast<std::uint64_t>(63)),
                storage));

            // 4. Top-Down-Pruning on Mid-Layer:
            EXPECT_FALSE(accessor.contains_range(
                EncodedKey(static_cast<std::uint64_t>(200)),
                EncodedKey(static_cast<std::uint64_t>(205)),
                storage));
            EXPECT_TRUE(accessor.contains_range(
                EncodedKey(static_cast<std::uint64_t>(496)),
                EncodedKey(static_cast<std::uint64_t>(503)),
                storage));
        }

        TEST(DyadicTraceTreeAccessorTest, RangeQueryPhase2ComplexAndWideSpans) {

            std::vector<TraceLevel> levels;
            levels.emplace_back(4, 2, 12);
            levels.emplace_back(4, 2, 8);
            levels.emplace_back(8, 2, 0);

            const DyadicTraceTree dtt(levels, StorageLayout::flat(16384));
            BitArray storage(16384);
            const DyadicTraceTreeAccessor accessor(dtt);

            const auto key = [](std::uint64_t v) { return EncodedKey(v); };

            accessor.insert(key(130), storage);    // close to 128 sibling trace
            accessor.insert(key(1024), storage);   // exact on dyadic interval
            accessor.insert(key(4095), storage);   // close to 4096
            accessor.insert(key(50000), storage);  // upper layer hit

            // 1. Sibling-Split in base layer (120 = left sibling, 135 = right sibling -> diff_level = 8)
            EXPECT_TRUE(accessor.contains_range(key(120), key(135), storage));
            EXPECT_FALSE(accessor.contains_range(key(110), key(127), storage));

            // 2. Multi-Layer-Split (250 .. 1100 including 1024)
            EXPECT_TRUE(accessor.contains_range(key(250), key(1100), storage));
            EXPECT_FALSE(accessor.contains_range(key(260), key(900), storage));

            // 3. On dyadic interval
            EXPECT_TRUE(accessor.contains_range(key(4090), key(4095), storage));
            EXPECT_FALSE(accessor.contains_range(key(4096), key(4200), storage));

            // 4. top level span
            EXPECT_TRUE(accessor.contains_range(key(49500), key(50500), storage));

            // 5. huge span ... conservatively true without probing
            EXPECT_TRUE(accessor.contains_range(key(70000), key(400000), storage));

            // 6. no false negatives for Strict
            EXPECT_TRUE(accessor.contains_range<RangeQueryPolicy::Strict>(key(120), key(135), storage));
            EXPECT_TRUE(accessor.contains_range<RangeQueryPolicy::Strict>(key(250), key(1100), storage));
            EXPECT_FALSE(accessor.contains_range<RangeQueryPolicy::Strict>(key(260), key(900), storage));
        }


    } // namespace
} // namespace bloomrf
