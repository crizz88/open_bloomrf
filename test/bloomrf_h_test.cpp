//
// Created by crizz on 11.12.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#include "open_bloomrf/open_bloomrf.h"

#include <gtest/gtest.h>
#include <cstdint>

namespace open_bloomrf {
    namespace {

        TEST(BloomRF_C_ABI_Test, CAbiLifecycleAndQueriesWork) {
            const bloomrf_config_t cfg{
                .expected_elements = 5'000,
                .bits_per_key = 12.0,
                .expected_range_length = 8,
                .correlated = false
            };

            open_bloomrf_filter_t* f = bloomrf_create(&cfg);
            ASSERT_NE(f, nullptr);
            EXPECT_GT(bloomrf_memory_bytes(f), 0U);

            bloomrf_insert_u64(f, 1000ULL);
            bloomrf_insert_i64(f, -250LL);
            bloomrf_insert_f64(f, 42.25);

            EXPECT_TRUE(bloomrf_contains_u64(f, 1000ULL));
            EXPECT_TRUE(bloomrf_contains_range_u64(f, 995ULL, 1005ULL));
            EXPECT_FALSE(bloomrf_contains_range_u64(f, 2000ULL, 3000ULL));

            EXPECT_TRUE(bloomrf_contains_i64(f, -250LL));
            EXPECT_TRUE(bloomrf_contains_range_i64(f, -260LL, -240LL));

            EXPECT_TRUE(bloomrf_contains_f64(f, 42.25));
            EXPECT_TRUE(bloomrf_contains_range_f64(f, 42.0, 43.0));

            bloomrf_destroy(f);
        }

        TEST(BloomRF_C_ABI_Test, StringFilter) {
            const bloomrf_config_t cfg{
                .expected_elements = 5'000,
                .bits_per_key = 12.0,
                .expected_range_length = 32,
                .correlated = false
            };
            open_bloomrf_filter_t* c_str = bloomrf_create_string(&cfg);
            ASSERT_NE(c_str, nullptr);

            bloomrf_insert_str(c_str, "Order_2026_01", 13);
            EXPECT_TRUE(bloomrf_contains_str(c_str, "order_2026_01", 13));
            EXPECT_TRUE(bloomrf_contains_range_str(c_str, "order_2026_00", 13, "order_2026_99", 13));
            EXPECT_FALSE(bloomrf_contains_range_str(c_str, "other_0000", 10, "other_9999", 10));

            bloomrf_destroy(c_str);
        }

    }
}