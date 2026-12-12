//
// Created by crizz on 10.12.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#include "open_bloomrf/dyadic/decomposer.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <vector>

namespace open_bloomrf {
    namespace {

    TEST(DyadicRangeDecomposerTest, TopSpanDecomposesLeftInnerAndRightTraces) {
        const TraceLevel top_layer(4, 1, 4);

        std::vector<DyadicSplitInterval> intervals;
        const bool cutoff = DyadicRangeDecomposer::decompose_top_span(
            35,
            420,
            top_layer,
            [&](DyadicSplitInterval iv) {
                intervals.push_back(iv);
                return false;
            });

        EXPECT_FALSE(cutoff);
        ASSERT_EQ(intervals.size(), 4);

        EXPECT_EQ(intervals[0].l_sub, 2);
        EXPECT_EQ(intervals[0].r_sub, 7);
        EXPECT_TRUE(intervals[0].seek_deep);

        EXPECT_EQ(intervals[1].l_sub, 8);
        EXPECT_EQ(intervals[1].r_sub, 15);
        EXPECT_FALSE(intervals[1].seek_deep);

        EXPECT_EQ(intervals[2].l_sub, 16);
        EXPECT_EQ(intervals[2].r_sub, 23);
        EXPECT_FALSE(intervals[2].seek_deep);

        EXPECT_EQ(intervals[3].l_sub, 24);
        EXPECT_EQ(intervals[3].r_sub, 26);
        EXPECT_TRUE(intervals[3].seek_deep);
    }

    TEST(DyadicRangeDecomposerTest, TopSpanTriggersCutoffWhenSpanExceedsSixTraces) {
        const TraceLevel top_layer(4, 1, 4); // width = 8

        std::vector<DyadicSplitInterval> intervals;
        const bool cutoff = DyadicRangeDecomposer::decompose_top_span(
            0,
            2000, // 2000 >> 4 = 125 >> 48
            top_layer,
            [&](DyadicSplitInterval iv) {
                intervals.push_back(iv);
                return false;
            });

        EXPECT_TRUE(cutoff);
    }

    TEST(DyadicRangeDecomposerTest, SurvivorsPruneOnZeroAndCutoffOnThreeOrMore) {
        const TraceLevel parent(4, 1, 4);
        const TraceLevel child(4, 1, 0);
        const DyadicSplitInterval parent_iv{0, 7, true};

        std::size_t calls = 0;
        EXPECT_FALSE(DyadicRangeDecomposer::decompose_survivors<RangeQueryPolicy::Lazy>(
            TraceMask(0ULL), parent_iv, parent, child, 0, 127,
            [&](DyadicSplitInterval) { ++calls; return false; }));
        EXPECT_EQ(calls, 0);

        EXPECT_TRUE(DyadicRangeDecomposer::decompose_survivors<RangeQueryPolicy::Lazy>(
            TraceMask(0b111ULL), parent_iv, parent, child, 0, 127,
            [&](DyadicSplitInterval) { ++calls; return false; }));
        EXPECT_EQ(calls, 0);
    }

    TEST(DyadicRangeDecomposerTest, LazyTracksBothEdgesAndAbortsOnInnerChild) {
        const TraceLevel parent(4, 1, 4);
        const TraceLevel child(4, 1, 0);
        const DyadicSplitInterval parent_iv{0, 7, true};
        {
            std::vector<DyadicSplitInterval> out;
            const bool aborted = DyadicRangeDecomposer::decompose_survivors<RangeQueryPolicy::Lazy>(
                TraceMask((1ULL << 0) | (1ULL << 3)),
                parent_iv, parent, child, 6, 53,
                [&](DyadicSplitInterval iv) { out.push_back(iv); return false; });

            EXPECT_FALSE(aborted);
            ASSERT_EQ(out.size(), 3);
            EXPECT_EQ(out[0].l_sub, 6);
            EXPECT_EQ(out[0].r_sub, 7);
            EXPECT_TRUE(out[0].seek_deep);

            EXPECT_EQ(out[1].l_sub, 8);
            EXPECT_EQ(out[1].r_sub, 15);
            EXPECT_FALSE(out[1].seek_deep);

            EXPECT_EQ(out[2].l_sub, 48);
            EXPECT_EQ(out[2].r_sub, 53);
            EXPECT_TRUE(out[2].seek_deep);
        }


        {
            std::vector<DyadicSplitInterval> out;
            const bool aborted = DyadicRangeDecomposer::decompose_survivors<RangeQueryPolicy::Lazy>(
                TraceMask(1ULL << 1),
                parent_iv, parent, child, 6, 53,
                [&](DyadicSplitInterval iv) { out.push_back(iv); return false; });

            EXPECT_TRUE(aborted);
            EXPECT_TRUE(out.empty());
        }

        {
            std::vector<DyadicSplitInterval> out;
            const bool aborted = DyadicRangeDecomposer::decompose_survivors<RangeQueryPolicy::Strict>(
                TraceMask(1ULL << 1),
                parent_iv, parent, child, 6, 53,
                [&](DyadicSplitInterval iv) { out.push_back(iv); return false; });

            EXPECT_FALSE(aborted);
            ASSERT_EQ(out.size(), 2);
            EXPECT_EQ(out[0].l_sub, 16);
            EXPECT_EQ(out[0].r_sub, 23);
            EXPECT_EQ(out[1].l_sub, 24);
            EXPECT_EQ(out[1].r_sub, 31);
        }
    }

    TEST(DyadicRangeDecomposerTest, ExtractsSurvivorBitsFromWord512Mask) {
        // Parent: height=8 -> levels_in_tree=7 -> width=128 (Word512!)
        const TraceLevel parent(8, 1, 4);
        const TraceLevel child(4, 1, 0);
        const DyadicSplitInterval parent_iv{0, 127, true};

        std::array<std::uint64_t, 8> words{};
        words[1] = 1ULL << 6;
        const TraceMask mask512(words);

        std::vector<DyadicSplitInterval> out;
        const bool aborted = DyadicRangeDecomposer::decompose_survivors<RangeQueryPolicy::Lazy>(
            mask512, parent_iv, parent, child, 1122, 1130,
            [&](DyadicSplitInterval iv) { out.push_back(iv); return false; });

        EXPECT_FALSE(aborted);
        ASSERT_EQ(out.size(), 2);
        EXPECT_EQ(out[0].l_sub, 1122);
        EXPECT_EQ(out[0].r_sub, 1127);
        EXPECT_TRUE(out[0].seek_deep);

        EXPECT_EQ(out[1].l_sub, 1128);
        EXPECT_EQ(out[1].r_sub, 1130);
        EXPECT_TRUE(out[1].seek_deep);
    }

    }
}