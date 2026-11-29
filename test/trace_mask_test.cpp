//
// Created by crizz on 27.11.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */
#include <gtest/gtest.h>

#include <open_bloomrf/access/trace_mask_strategy.hpp>
#include <open_bloomrf/storage/bit_array.hpp>

#include "open_bloomrf/access/piecewise_monotone_trace_mask_strategy.hpp"
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"

namespace {
    using bloomrf::TraceMask;
    using bloomrf::TraceMaskStrategy;
    using bloomrf::BitArray;

    TEST(TraceMaskTest, Construct64) {
        const auto mask1 = TraceMask({0ULL});
        const auto mask2 = TraceMask({1ULL});

        EXPECT_EQ(mask1.word_count(), 1);
        EXPECT_EQ(mask2.word_count(), 1);
        EXPECT_EQ(mask1.words().back(), 0ULL);
        EXPECT_EQ(mask2.words().back(), 1ULL);

    }

    TEST(TraceMaskTest, Construct128) {
        const auto mask1 = TraceMask({0ULL, 0ULL});
        const auto mask2 = TraceMask({0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 1ULL});

        EXPECT_EQ(mask1.word_count(), 8);
        EXPECT_EQ(mask2.word_count(), 8);
        EXPECT_EQ(mask1.words().front(), 0ULL);
        EXPECT_EQ(mask2.words().front(), 0ULL);
        EXPECT_EQ(mask1.words().back(), 0ULL);
        EXPECT_EQ(mask2.words().back(), 1ULL);

    }


    TEST(TraceMaskTest, ProbeTraceMask) {
        const auto mask1 = TraceMask({0ULL});
        const auto mask2 = TraceMask({0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 1ULL});
        const auto mask3 = TraceMask({1ULL});
        auto bitarray = BitArray(2);
        auto& block1 = bitarray.block(0);
        auto& block2 = bitarray.block(64);

        block2.or_word(7, mask3.words().back());

        EXPECT_FALSE(block1.any_word(0, mask3.words().back()));
        EXPECT_FALSE(block1.any_word(7, mask3.words().back()));
        EXPECT_TRUE(block2.any_word(7, mask3.words().back()));
        EXPECT_TRUE(block2.any_block(std::span<const std::uint64_t, bloomrf::CachelineBlock::kWords>(mask2.words())));

        block1.or_block(std::span<const std::uint64_t, bloomrf::CachelineBlock::kWords>(mask2.words()));
        EXPECT_TRUE(block1.any_word(7, mask3.words().back()));

        block2.or_word(2, mask3.words().back() << 31);

        EXPECT_TRUE(block2.any_word(2, mask3.words().back() << 31));

    }
    TEST(TraceMaskTest, CreateTraceStrategy) {
        using bloomrf::TraceLevel;
        using bloomrf::PiecewiseMonotoneTraceMaskStrategy;
        using bloomrf::DyadicTraceTree;
        constexpr uint64_t key = 23;
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        std::vector<TraceLevel> levels;
        for (int i = 0; i < 4; ++i) {
            levels.emplace_back(3,1);
        }


        const auto dtt = DyadicTraceTree(levels, bloomrf::StorageLayout::flat(1024));

        std::vector<TraceMask> mask;
        for (int i = 0; i < 4; ++i) {
            mask.emplace_back(strategy.mask_for((key>>(i*4)), 0 /*comes from hash*/, dtt.levels()[i]));
        }

        EXPECT_EQ(mask[0].word_count(), 1);
        EXPECT_EQ(mask[0].words().back(), 1 << 3);
        EXPECT_EQ(mask[1].words().back(), 1 << 1);
        EXPECT_EQ(mask[2].words().back(), 1);
        EXPECT_EQ(mask[3].words().back(), 1);

        EXPECT_EQ(mask[0].words().front(), 1 << 3);
        EXPECT_EQ(mask[1].words().front(), 1 << 1);
        EXPECT_EQ(mask[2].words().front(), 1);
        EXPECT_EQ(mask[3].words().front(), 1);

        EXPECT_EQ(mask[0].word(), 1 << 3);
        EXPECT_EQ(mask[1].word(), 1 << 1);
        EXPECT_EQ(mask[2].word(), 1);
        EXPECT_EQ(mask[3].word(), 1);

    }
}
