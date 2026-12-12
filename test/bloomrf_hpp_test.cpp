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

#include "open_bloomrf/open_bloomrf.hpp"

#include <gtest/gtest.h>
#include <cstdint>
#include <tuple>
#include <vector>

namespace open_bloomrf {
    namespace {

        TEST(BloomRFTest, SupportsAllKeyTypesAndStrictDomainBounds) {
            // 1. Signed int64_t
            auto filter_i64 = BloomRF<>::create({
                .expected_elements = 10'000,
                .bits_per_key = 12.0,
                .expected_range_length = 16
            });

            filter_i64.insert(std::int64_t{-500});
            filter_i64.insert(std::int64_t{0});
            filter_i64.insert(std::int64_t{42});

            EXPECT_TRUE(filter_i64.contains(std::int64_t{-500}));
            EXPECT_TRUE(filter_i64.contains(std::int64_t{42}));
            EXPECT_TRUE(filter_i64.contains_range(std::int64_t{-510}, std::int64_t{-490}));
            EXPECT_FALSE(filter_i64.contains_range(std::int64_t{100}, std::int64_t{200}));

            // 2. Double & 2x32-Bit-Tuple
            auto filter_f64 = BloomRF<>::create({.expected_elements = 1'000, .bits_per_key = 16.0});
            filter_f64.insert(-12.5);
            filter_f64.insert(3.14159);

            ASSERT_LT(EncodedKey(static_cast<std::float64_t>(3.0)).key(), EncodedKey(static_cast<std::float64_t>(3.14159)).key());
            ASSERT_LT(EncodedKey(static_cast<std::float64_t>(3.14159)).key(), EncodedKey(static_cast<std::float64_t>(3.2)).key());

            EXPECT_TRUE(filter_f64.contains(-12.5));
            EXPECT_TRUE(filter_f64.contains_range(3.0, 3.2));
            EXPECT_FALSE(filter_f64.contains_range(10.0, 20.0));

            filter_f64.insert(std::make_tuple(std::uint32_t{7}, std::uint32_t{99}));
            EXPECT_TRUE(filter_f64.contains(std::make_tuple(std::uint32_t{7}, std::uint32_t{99})));

            // 3. Strict-Domain-Pruning from Sample
            std::vector<EncodedKey> sample;
            for (std::uint64_t k = 10'000; k <= 20'000; k += 100) {
                sample.emplace_back(k);
            }
            auto bounded =
                BloomRF<>
                    ::create_from_sample(sample, {
                        .expected_elements = 1'000,
                        .bits_per_key = 12.0,
                        .strict_domain = true
                    });
            bounded.insert(std::uint64_t{15'000});

            EXPECT_TRUE(bounded.contains(std::uint64_t{15'000}));
            EXPECT_FALSE(bounded.contains(std::uint64_t{500}));
            EXPECT_FALSE(bounded.contains_range(std::uint64_t{1}, std::uint64_t{9'999}));
        }

        TEST(BloomRFTest, StringFilterSupportsPrefixRangeAndCaseInsensitivePointLookup) {
            auto str_filter = StringBloomRF::create({
                .expected_elements = 10'000,
                .bits_per_key = 12.0,
                .expected_range_length = 64
            });

            str_filter.insert(std::string_view{"User_0010_Alpha"});
            str_filter.insert(std::string_view{"User_0050_Beta"});
            str_filter.insert(std::string_view{"short"});

            EXPECT_TRUE(str_filter.contains(std::string_view{"user_0010_alpha"}));
            EXPECT_TRUE(str_filter.contains(std::string_view{"SHORT"}));
            EXPECT_FALSE(str_filter.contains(std::string_view{"user_0010_gamma"}));

            EXPECT_TRUE(str_filter.contains_range(
                std::string_view{"user_0005"},
                std::string_view{"user_0020"}));
            EXPECT_FALSE(str_filter.contains_range(
                std::string_view{"zzzz_0001"},
                std::string_view{"zzzz_9999"}));


        }

    }
}