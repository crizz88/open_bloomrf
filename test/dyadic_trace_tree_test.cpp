//
// Created by crizz on 23.10.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#include <gtest/gtest.h>

#include <open_bloomrf/dyadic/dyadic_trace_tree.hpp>

namespace {

using open_bloomrf::DyadicTraceTree;
using open_bloomrf::StorageAreaType;
using open_bloomrf::StorageLayout;
using open_bloomrf::StorageRegion;
using open_bloomrf::TraceLevel;

    TEST(DyadicTraceTreeTest, StoresTopLevelAndLevelsSimple) {
        std::vector<TraceLevel> levels;
        for (int i = 0; i < 9; ++i) {
            levels.emplace_back(7, 1);
        }

        const DyadicTraceTree tree{
            levels,
            StorageLayout::flat(1024)
        };

        EXPECT_EQ(tree.top_level(), 63);
        EXPECT_EQ(tree.levels().size(), levels.size());
        EXPECT_EQ(tree.level(0).width(), 64);
        EXPECT_EQ(tree.level(1).area(), StorageAreaType::None);
    }

TEST(DyadicTraceTreeTest, StoresTopLevelAndLevels) {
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

    const DyadicTraceTree tree{
        levels,
        StorageLayout::segmented(1ULL << 19, 1ULL << (21 - 3), 1ULL << 17)
    };

    EXPECT_EQ(tree.top_level(), 53);
    EXPECT_EQ(tree.levels().size(), levels.size());
    EXPECT_EQ(tree.level(5).width(), 64);
    EXPECT_EQ(tree.level(0).area(), StorageAreaType::Exact);
    EXPECT_EQ(tree.level(1).area(), StorageAreaType::Mid);
    EXPECT_EQ(tree.level(2).area(), StorageAreaType::Mid);
    EXPECT_EQ(tree.level(3).area(), StorageAreaType::Mid);
    EXPECT_EQ(tree.level(8).area(), StorageAreaType::Tail);
    const auto exact = tree.region_for(0);
    const auto mid = tree.region_for(1);
    const auto tail = tree.region_for(8);

    EXPECT_EQ(exact.byte_offset(), 0);
    EXPECT_EQ(exact.byte_length(), 1ULL << 18);
    EXPECT_EQ(exact.end_byte(), 1ULL << 18);

    EXPECT_EQ(mid.byte_offset(), 1ULL << 18);
    EXPECT_EQ(mid.byte_length(), 1ULL << 17);
    EXPECT_EQ(mid.end_byte(), (1ULL << 18) | (1ULL << 17));

    EXPECT_EQ(tail.byte_offset(), (1ULL << 18) | (1ULL << 17));
    EXPECT_EQ(tail.byte_length(), 1ULL << 17);
    EXPECT_EQ(tail.end_byte(), 1ULL << 19);
}

TEST(DyadicTraceTreeTest, RejectsEmptyLevelList) {
    const std::vector<TraceLevel> levels{};

    EXPECT_THROW(
        DyadicTraceTree(levels, StorageLayout::flat(1024)),
        std::invalid_argument
    );
}

TEST(DyadicTraceTreeTest, RejectsInvalidLevelIndex) {
    const std::vector<TraceLevel> levels{
        TraceLevel{8, 1, 0, StorageAreaType::None}
    };

    const DyadicTraceTree tree{
        levels,
        StorageLayout::flat(4096)
    };

    EXPECT_THROW(static_cast<void>(tree.level(1)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(tree.region_for(1)), std::out_of_range);
}

TEST(DyadicTraceTreeTest, RegionsAreContiguous) {
    const std::vector<TraceLevel> levels{
        TraceLevel{10, 1, 43, StorageAreaType::Exact},
        TraceLevel{7, 1, 7, StorageAreaType::Mid},
        TraceLevel{7, 1, 0, StorageAreaType::Tail}
    };

    const DyadicTraceTree tree{
        levels,
        StorageLayout::segmented(1ULL << 19, 1ULL << (21 - 3), 1ULL << 17)
    };

    const auto exact = tree.region_for(0);
    const auto mid = tree.region_for(1);
    const auto tail = tree.region_for(2);

    EXPECT_EQ(exact.end_byte(), mid.byte_offset());
    EXPECT_EQ(mid.end_byte(), tail.byte_offset());
    EXPECT_EQ(tail.end_byte(), 1ULL << 19);
}

} // namespace