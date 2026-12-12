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
#include "open_bloomrf/access/reverse_piecewise_monotone_mask_strategy.hpp"
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"

namespace {
    using open_bloomrf::TraceMask;
    using open_bloomrf::TraceMaskStrategy;
    using open_bloomrf::BitArray;
    using open_bloomrf::TraceLevel;
    using open_bloomrf::PiecewiseMonotoneTraceMaskStrategy;
    using open_bloomrf::DyadicTraceTree;

    TEST(TraceMaskTest, Construct64) {
        const auto mask1 = TraceMask(0ULL);
        const auto mask2 = TraceMask(1ULL);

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
        const auto mask2 = TraceMask({0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 0ULL, 1ULL});
        const auto mask3 = TraceMask({1ULL});
        auto bitarray = BitArray(2);
        auto& block1 = bitarray.block(0);
        auto& block2 = bitarray.block(64);

        block2.or_word(7, mask3.words().back());

        EXPECT_FALSE(block1.any_word(0, mask3.words().back()));
        EXPECT_FALSE(block1.any_word(7, mask3.words().back()));
        EXPECT_TRUE(block2.any_word(7, mask3.words().back()));
        EXPECT_TRUE(block2.any_block(std::span<const std::uint64_t, open_bloomrf::CachelineBlock::kWords>(mask2.words())));

        block1.or_block(std::span<const std::uint64_t, open_bloomrf::CachelineBlock::kWords>(mask2.words()));
        EXPECT_TRUE(block1.any_word(7, mask3.words().back()));

        block2.or_word(2, mask3.words().back() << 31);

        EXPECT_TRUE(block2.any_word(2, mask3.words().back() << 31));

    }
    TEST(TraceMaskTest, CreateTraceStrategy) {
        constexpr uint64_t key = 23;
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        std::vector<TraceLevel> levels;
        for (int i = 0; i < 4; ++i) {
            levels.emplace_back(3,1);
        }


        const auto dtt = DyadicTraceTree(levels, open_bloomrf::StorageLayout::flat(1024));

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

    TEST(TraceMaskTest, CreatePointFromRange) {
        constexpr uint64_t key = 23;
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        std::vector<TraceLevel> levels;
        for (int i = 0; i < 4; ++i) {
            levels.emplace_back(3,1);
        }

        const auto dtt = DyadicTraceTree(levels, open_bloomrf::StorageLayout::flat(1024));

        std::vector<TraceMask> pmask;
        for (int i = 0; i < 4; ++i) {
            pmask.emplace_back(strategy.mask_for((key>>(i*4)), 0 /*comes from hash*/, dtt.levels()[i]));
        }

        std::vector<TraceMask> rmask;
        for (int i = 0; i < 4; ++i) {
            rmask.emplace_back(strategy.mask_for((key>>(i*4)), (key>>(i*4)), 0 /*comes from hash*/, dtt.levels()[i]));
        }

        for (int i = 0; i < 4; ++i) {
            EXPECT_EQ(pmask[i].word(), rmask[i].word());
        }

    }

    TEST(TraceMaskTest, CompareRangeMask) {
        constexpr uint64_t lkey = 22, rkey = 23;
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        const TraceLevel level(3, 1);

        const auto mask = strategy.mask_for(lkey, rkey, 0, level);

        EXPECT_EQ(std::popcount(mask.word()), 2);
        EXPECT_EQ(mask.word(), 0b1100);

    }
    TEST(TraceMaskTest, CompareRangeMask4) {
        constexpr uint64_t lkey = 20, rkey = 23;
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        const TraceLevel level(3, 1);
        const auto mask = strategy.mask_for(lkey, rkey, 0, level);

        EXPECT_EQ(std::popcount(mask.word()), 4);
        EXPECT_EQ(mask.word(), 0b1111);

    }

    TEST(TraceMaskTest, CompareRangeMaskReverse) {
        constexpr uint64_t lkey = 22, rkey = 23;
        const auto strategy = open_bloomrf::ReversePiecewiseMonotoneTraceMaskStrategy();

        const TraceLevel level(3, 1);

        const auto mask = strategy.mask_for(lkey, rkey, 0, level);

        EXPECT_EQ(std::popcount(mask.word()), 2);
        EXPECT_EQ(mask.word(), 0b11);

    }

    TEST(TraceMaskTest, FullWord64RangeMask) {
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        const TraceLevel level(7, 1);

        const auto mask = strategy.mask_for(0, 63, 0, level);
        EXPECT_EQ(mask.word_count(), 1);
        EXPECT_EQ(mask.word(), ~std::uint64_t{0});
        EXPECT_EQ(std::popcount(mask.word()), 64);
    }

    TEST(TraceMaskTest, FullWord512RangeMask) {
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        const TraceLevel level(10, 1);

        const auto mask = strategy.mask_for(0, 511, 0, level);

        EXPECT_EQ(mask.word_count(), 8);
        for (std::size_t w = 0; w < 8; ++w) {
            EXPECT_EQ(mask.word(w), ~std::uint64_t{0});
        }
    }

    TEST(TraceMaskTest, CacheLineCrossWordRangeMask) {
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        const TraceLevel level(10, 1);

        const auto mask = strategy.mask_for(60, 130, 0, level);

        EXPECT_EQ(mask.word_count(), 8);
        EXPECT_EQ(mask.word(0), 0xF000'0000'0000'0000ULL);
        EXPECT_EQ(mask.word(1), ~std::uint64_t{0});
        EXPECT_EQ(mask.word(2), 0b111ULL);
        for (std::size_t w = 3; w < 8; ++w) {
            EXPECT_EQ(mask.word(w), 0ULL);
        }
    }

    TEST(TraceMaskTest, SubwordSlotSelection) {
        const auto strategy = PiecewiseMonotoneTraceMaskStrategy();
        const auto rev_strategy = open_bloomrf::ReversePiecewiseMonotoneTraceMaskStrategy();

        const TraceLevel nibble_level(3, 1); // width = 4, h_sub = 3
        const auto pmask_nibble = strategy.mask_for(2, 15, nibble_level); // Bit 2 + 60 = 62
        EXPECT_EQ(pmask_nibble.word(), std::uint64_t{1} << 62);

        const TraceLevel byte_level(4, 1); // width = 8, h_sub = 7
        const auto rmask_byte = strategy.mask_for(2, 3, 3, byte_level);
        EXPECT_EQ(rmask_byte.word(), std::uint64_t{0b1100} << 24);

        const auto rev_byte = rev_strategy.mask_for(2, 3, 3, byte_level);
        EXPECT_EQ(rev_byte.word(), std::uint64_t{0b0011'0000} << 24);

        const TraceLevel word32_level(6, 1); // width = 32, h_sub = 31
        const auto rmask_32 = strategy.mask_for(0, 31, 1, word32_level);
        EXPECT_EQ(rmask_32.word(), 0xFFFF'FFFF'0000'0000ULL);

        const TraceLevel word128_level(8, 1); // width = 128
        const auto rmask_128 = strategy.mask_for(112, 125, 3, word128_level);

        for (std::size_t w = 0; w < 7; ++w) {
            EXPECT_EQ(rmask_128.words()[w], 0x0ULL);
        }
        EXPECT_EQ(rmask_128.words()[7], 0x3FFF'0000'0000'0000ULL);

    }


    TEST(TraceMaskTest, NormalizeRestoresCanonicalBitPositions) {
        const PiecewiseMonotoneTraceMaskStrategy normal_strategy;
        const open_bloomrf::ReversePiecewiseMonotoneTraceMaskStrategy reverse_strategy;

        // 1. Word64-Trace (height=4 -> width=8, subword=3 -> Offset = 24 Bits)
        const TraceLevel level8(4, 1);
        const auto m_norm_8 = normal_strategy.mask_for(2, 5, 3, level8);
        const auto m_rev_8  = reverse_strategy.mask_for(2, 5, 3, level8);

        const auto restored_norm_8 = normal_strategy.normalize(m_norm_8, 3, level8);
        const auto restored_rev_8  = reverse_strategy.normalize(m_rev_8, 3, level8);

        EXPECT_EQ(restored_norm_8.word(), 0x3CULL);
        EXPECT_EQ(restored_rev_8.word(),  0x3CULL);

        // 2. Several Trace Subwords (height=8 -> width=128, subword=2 -> Offset = 256 Bits = Word 4..5)
        const TraceLevel level128(8, 1);

        const auto m_norm_128 = normal_strategy.mask_for(3, 125, 2, level128);
        const auto m_rev_128  = reverse_strategy.mask_for(3, 125, 2, level128);

        const auto restored_norm_128 = normal_strategy.normalize(m_norm_128, 2, level128);
        const auto restored_rev_128  = reverse_strategy.normalize(m_rev_128, 2, level128);

        EXPECT_EQ(restored_norm_128.word(0), ~0ULL << 3);
        EXPECT_EQ(restored_norm_128.word(1), ~0ULL >> 2);
        EXPECT_EQ(restored_rev_128.word(0),  ~0ULL << 3);
        EXPECT_EQ(restored_rev_128.word(1),  ~0ULL >> 2);
        for (std::size_t w = 2; w < 8; ++w) {
            EXPECT_EQ(restored_norm_128.word(w), 0ULL);
            EXPECT_EQ(restored_rev_128.word(w),  0ULL);
        }

        // 3. Full 512-Bit-CacheLine (height=10 -> width=512, subword=0)
        const TraceLevel level512(10, 1);
        const auto m_rev_512 = reverse_strategy.mask_for(0, 511, 0, level512);
        const auto restored_rev_512 = reverse_strategy.normalize(m_rev_512, 0, level512);
        for (std::size_t w = 0; w < 8; ++w) {
            EXPECT_EQ(restored_rev_512.word(w), ~0ULL);
        }
        const auto m_rev_pt0 = reverse_strategy.mask_for(0, 0, level512);
        const auto restored_rev_pt0 = reverse_strategy.normalize(m_rev_pt0, 0, level512);
        EXPECT_EQ(restored_rev_pt0.word(0), 1ULL);
    }


}
