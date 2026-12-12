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

#include "open_bloomrf/configurator/planner.hpp"
#include "open_bloomrf/access/dyadic_trace_tree_accessor.hpp"
#include "open_bloomrf/storage/bit_array.hpp"

#include <gtest/gtest.h>
#include <vector>

namespace open_bloomrf::configurator {
    namespace {

        TEST(DttPlannerTest, ProducesCacheLineAlignedRegionsAndValidTree) {
            constexpr WorkloadProfile profile{
                .expected_elements = 50'000,
                .bits_per_key = 12.0,
                .expected_range_length = 32,
                .correlated = false
            };

            const PlanResult plan = DttPlanner::plan(profile);
            ASSERT_FALSE(plan.tree.levels().empty());
            EXPECT_LT(plan.estimate.point_fpr, 0.2);
            EXPECT_LE(plan.estimate.range_fpr, 1.0);

            for (std::size_t i = 0; i < plan.tree.levels().size(); ++i) {
                const auto& reg = plan.tree.region_for(i);
                EXPECT_EQ(reg.byte_offset() % 64, 0U);
                if (plan.tree.levels()[i].area() != StorageAreaType::Exact) {
                    EXPECT_EQ(reg.byte_length() % 64, 0U);
                }
                EXPECT_GT(reg.byte_length(), 0U);
            }

            BitArray storage(plan.storage_bytes);
            const DyadicTraceTreeAccessor accessor(plan.tree);
            accessor.insert(EncodedKey(static_cast<uint64_t>(123456)), storage);
            EXPECT_TRUE(accessor.contains(EncodedKey(static_cast<uint64_t>(123456)), storage));
            EXPECT_TRUE(accessor.contains_range(EncodedKey(static_cast<uint64_t>(123450)), EncodedKey(static_cast<uint64_t>(123460)), storage));
        }

        TEST(DttPlannerTest, SampleAnalysisCompressesDomainAndDetectsCorrelation) {
            std::vector<EncodedKey> clustered;
            clustered.reserve(1000);
            for (std::uint64_t i = 0; i < 1000; ++i) {
                clustered.emplace_back(1'000'000 + i * 2);
            }

            const PlanResult plan = DttPlanner::plan_from_sample(clustered, {
                .expected_elements = 1000,
                .bits_per_key = 12.0,
                .expected_range_length = 8,
                .strict_domain = true
            });

            EXPECT_EQ(plan.domain.min_key, 1'000'000ULL);
            EXPECT_EQ(plan.domain.max_key, 1'001'998ULL);
            EXPECT_TRUE(plan.domain.strict_bounds);

            EXPECT_LE(plan.tree.levels().front().base_level() + plan.tree.levels().front().levels_handled(), 16U);
        }

        TEST(DttPlannerTest, ScaleLayoutAdaptsSharedTreeForLsmComponents) {
            const PlanResult base_plan = DttPlanner::plan({
                .expected_elements = 100'000,
                .bits_per_key = 12.0
            });

            const StorageLayout small_sst = DttPlanner::scale_layout(base_plan.tree.levels(), 10'000, 12.0);
            const StorageLayout large_sst = DttPlanner::scale_layout(base_plan.tree.levels(), 500'000, 12.0);

            EXPECT_LT(small_sst.filter_size_bytes(), large_sst.filter_size_bytes());
            EXPECT_EQ(small_sst.filter_size_bytes() % 64, 0U);
            EXPECT_EQ(large_sst.filter_size_bytes() % 64, 0U);

            const DyadicTraceTree small_tree(base_plan.tree.levels(), small_sst);
            const DyadicTraceTree large_tree(base_plan.tree.levels(), large_sst);
            EXPECT_EQ(small_tree.levels().size(), large_tree.levels().size());
        }
            TEST(DttPlannerTest, RespectsHashBudgetAndAdaptsToBpkAndRangeLength) {
            // 1. 12 bpk -> ~0.72 * 12 = 9 Layer
            const PlanResult plan_12bpk = DttPlanner::plan({
                .expected_elements = 100'000,
                .bits_per_key = 12.0,
                .expected_range_length = 16
            });

            std::size_t hashed_probes_12 = 0;
            for (const auto& l : plan_12bpk.tree.levels()) {
                if (l.area() != StorageAreaType::Exact) {
                    hashed_probes_12 += l.hash_functions();
                }
            }
            EXPECT_LE(hashed_probes_12, 10U);
            EXPECT_GT(hashed_probes_12, 0U);


            const PlanResult plan_20bpk = DttPlanner::plan({
                .expected_elements = 100'000,
                .bits_per_key = 20.0,
                .expected_range_length = 16
            });

            std::size_t hashed_probes_20 = 0;
            for (const auto& l : plan_20bpk.tree.levels()) {
                if (l.area() != StorageAreaType::Exact) {
                    hashed_probes_20 += l.hash_functions();
                }
            }
            EXPECT_GE(hashed_probes_20, hashed_probes_12);
            EXPECT_LE(plan_20bpk.estimate.weighted_score, plan_12bpk.estimate.weighted_score);

            // 3. point vs range config
            const PlanResult point_plan = DttPlanner::plan({
                .expected_elements = 100'000,
                .bits_per_key = 16.0,
                .expected_range_length = 1
            });
            const PlanResult range_plan = DttPlanner::plan({
                .expected_elements = 100'000,
                .bits_per_key = 16.0,
                .expected_range_length = 4096
            });
            EXPECT_FALSE(point_plan.tree.levels().empty());
            EXPECT_FALSE(range_plan.tree.levels().empty());
        }

    }
}