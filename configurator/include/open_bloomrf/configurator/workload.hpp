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
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>

#include "open_bloomrf/access/encoded_key.hpp"

namespace open_bloomrf::configurator {

    struct KeyDomain {
        std::uint64_t min_key{0};
        std::uint64_t max_key{~std::uint64_t{0}};
        bool          strict_bounds{false};
    };

    struct WorkloadProfile {
        std::size_t  expected_elements{100'000};
        double       bits_per_key{12.0};
        std::size_t  expected_range_length{16};
        bool         correlated{false};
        bool         strict_domain{false};
        double       point_weight{12.96}; // 3.6^2 aus AdvFPRw
        double       max_exact_ratio{0.55};
        std::uint8_t active_key_bits{64};
    };

    struct SampleAnalysis {
        WorkloadProfile profile{};
        KeyDomain       domain{};
    };

    class WorkloadAnalyzer {
    public:
        [[nodiscard]] static SampleAnalysis from_sample(
            std::span<const EncodedKey> sample_keys,
            WorkloadProfile base = {}) noexcept
        {
            if (sample_keys.empty()) {
                return {.profile = base, .domain = {}};
            }

            std::uint64_t min_k = ~std::uint64_t{0};
            std::uint64_t max_k = 0;
            for (const auto& ek : sample_keys) {
                min_k = std::min(min_k, ek.key());
                max_k = std::max(max_k, ek.key());
            }

            const std::uint64_t span = max_k - min_k;
            const auto active_bits = static_cast<std::uint8_t>(std::max<unsigned>(8, std::bit_width(span)));
            base.active_key_bits = std::min(base.active_key_bits, active_bits);

            const double ideal_bits = std::log2(static_cast<double>(sample_keys.size()) + 1.0);
            if (static_cast<double>(active_bits) < ideal_bits * 1.35) {
                base.correlated = true;
            }

            return {
                .profile = base,
                .domain = {
                    .min_key = min_k,
                    .max_key = max_k,
                    .strict_bounds = base.strict_domain
                }
            };
        }
    };

}