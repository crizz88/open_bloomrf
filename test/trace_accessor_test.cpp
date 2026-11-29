//
// Created by crizz on 16.11.26.
//

#include <gtest/gtest.h>
#include "open_bloomrf/access/trace_accessor.hpp"

#include "open_bloomrf/access/piecewise_monotone_trace_mask_strategy.hpp"

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

namespace {
    using bloomrf::TraceAccessor;
    using bloomrf::StorageLayout;
    using bloomrf::TraceLevel;
    using bloomrf::DyadicTraceTree;
    using bloomrf::TraceMaskStrategy;

    TEST(StorageBitArrayTest, Initialization) {
        //     std::vector<TraceLevel> levels;
        //     for (int i = 0; i < 9; ++i) {
        //         levels.emplace_back(7, 1);
        //     }
        //
        //     const DyadicTraceTree tree{
        //         levels,
        //         StorageLayout::flat(1024)
        //     };
        //
        //     TraceAccessor accessor{
        //         &tree,
        //         0,
        //         tree.region_for(0),
        //         TraceMaskStrategy::mask_for(14, levels[0]));
        //     accessor.set();
        //
        //     if (accessor.any()) {
        //         // Trace ist gesetzt
        //     }
        // }
        //     EXPECT_NO_THROW(BitArray array(16));
        //     EXPECT_NO_THROW(BitArray bits(16); auto& ret = bits.block(1));
        //     EXPECT_THROW(BitArray array(0), std::invalid_argument);
    }
}

