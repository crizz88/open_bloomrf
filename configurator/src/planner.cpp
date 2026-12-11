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

#include "open_bloomrf/configurator/planner.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace bloomrf::configurator {

namespace {

    [[nodiscard]] constexpr std::size_t align_up_64(std::size_t bytes) noexcept {
        return (bytes + 63) & ~std::size_t{63};
    }

    struct TemplateSpec {
        std::uint8_t mid_h;
        std::uint8_t mid_k;
        std::uint8_t tail_h;
        std::uint8_t tail_k;
    };

    [[nodiscard]] std::vector<TraceLevel> build_levels(
        std::uint8_t exact_base,
        bool use_exact,
        std::uint8_t active_top_bit,
        const TemplateSpec& tpl,
        std::size_t max_hashed_probes,
        bool use_flat_pool)
    {
        std::vector<TraceLevel> levels;
        std::uint8_t cursor = active_top_bit;

        if (use_exact && exact_base < cursor) {
            const auto exact_covered = static_cast<std::uint8_t>(cursor - exact_base);
            const auto exact_h = std::min<std::uint8_t>(10, exact_covered);
            cursor = exact_base;
            levels.emplace_back(exact_h, 1, cursor, StorageAreaType::Exact);
        }

        std::size_t used_probes = 0;

        // 1. Mid-Layer
        const auto target_tail_bits = static_cast<std::uint8_t>((cursor * 2) / 3);
        while (cursor > target_tail_bits && cursor >= tpl.mid_h) {
            if (used_probes + tpl.mid_k + 2 > max_hashed_probes) {
                break;
            }
            cursor -= tpl.mid_h;
            levels.emplace_back(
                tpl.mid_h, tpl.mid_k, cursor,
                use_flat_pool ? StorageAreaType::None : StorageAreaType::Mid);
            used_probes += tpl.mid_k;
        }

        // 2. Tail-Layer
        while (cursor > 0) {
            const std::size_t rem_probes = (max_hashed_probes > used_probes)
                ? (max_hashed_probes - used_probes)
                : 1;


            const auto needed_h = static_cast<std::uint8_t>((cursor + rem_probes - 1) / rem_probes);
            const auto h = std::min<std::uint8_t>(cursor, std::clamp<std::uint8_t>(needed_h, tpl.tail_h, 10));

            cursor -= h;
            levels.emplace_back(
                h, tpl.tail_k, cursor,
                use_flat_pool ? StorageAreaType::None : StorageAreaType::Tail);
            used_probes += tpl.tail_k;
        }

        return levels;
    }

    }

    PlanResult DttPlanner::plan(const WorkloadProfile& workload) {
        const std::size_t n = std::max<std::size_t>(1, workload.expected_elements);
        const auto total_bits = static_cast<std::size_t>(
            std::ceil(static_cast<double>(n) * workload.bits_per_key));
        const std::size_t total_bytes = align_up_64(std::max<std::size_t>(64, (total_bits + 7) / 8));
        const std::uint8_t top_bit = std::clamp<std::uint8_t>(workload.active_key_bits, 8, 64);

        // Target-Hash-Budget (~0.72 * bits_per_key)
        const auto max_hashed_probes = std::max<std::size_t>(
            5,
            std::llround(workload.bits_per_key * 0.72));

        const double effective_exact_cap = workload.correlated
            ? std::min(workload.max_exact_ratio, 0.35)
            : workload.max_exact_ratio;

        const auto max_exact_bits = static_cast<std::size_t>(
            static_cast<double>(total_bytes * 8) * effective_exact_cap);

        std::uint8_t exact_covered = 0;
        if (max_exact_bits >= 512) {
            const auto raw_cov = static_cast<std::uint8_t>(std::bit_width(max_exact_bits) - 1);
            exact_covered = std::clamp<std::uint8_t>(raw_cov, 9, 24);
        }

        const std::uint8_t exact_base = static_cast<std::uint8_t>(64 - exact_covered);
        const std::size_t exact_bytes_candidate = (exact_covered >= 9)
            ? (std::size_t{1} << (exact_covered - 3))
            : 0;

        const bool use_exact = (exact_covered >= 9)
                            && (exact_base < top_bit)
                            && (exact_bytes_candidate + 128 <= total_bytes);
        const std::size_t exact_bytes = use_exact ? exact_bytes_candidate : 0;

        constexpr std::array<TemplateSpec, 3> templates{{
            {4, 1, 7, 1}, // Point-optimized
            {3, 2, 7, 1}, // Balanced
            {3, 3, 7, 1}  // Long-Range-Pruning-optimized
        }};

        std::vector<TraceLevel> best_levels = build_levels(
            0, false, top_bit, templates[0], max_hashed_probes, true);
        std::size_t best_mid_bytes = 0;
        bool best_is_flat = true;
        FprEstimate best_est{.weighted_score = std::numeric_limits<double>::infinity()};

        auto try_candidate = [&](const std::vector<TraceLevel>& levels, bool is_flat, std::size_t mid_b) {
            const StorageLayout layout = is_flat
                ? StorageLayout::flat(total_bytes)
                : StorageLayout::segmented(total_bytes, exact_bytes, mid_b);
            const DyadicTraceTree candidate(levels, layout);
            const FprEstimate est = FprModel::estimate(candidate, workload);
            if (std::isfinite(est.weighted_score) && est.weighted_score <= best_est.weighted_score) {
                best_levels = levels;
                best_mid_bytes = mid_b;
                best_is_flat = is_flat;
                best_est = est;
            }
        };

        // 1. Flat-Candidate
        for (const auto& tpl : templates) {
            try_candidate(
                build_levels(0, false, top_bit, tpl, max_hashed_probes, true),
                true,
                0);
        }

        // 2. Segmented-Candidate
        const std::size_t rem_bytes = total_bytes - exact_bytes;
        for (const auto& tpl : templates) {
            auto levels = build_levels(
                exact_base, use_exact, top_bit, tpl, max_hashed_probes, false);
            const bool has_mid = std::any_of(levels.begin(), levels.end(),
                [](const TraceLevel& l) { return l.area() == StorageAreaType::Mid; });
            const bool has_tail = std::any_of(levels.begin(), levels.end(),
                [](const TraceLevel& l) { return l.area() == StorageAreaType::Tail; });

            if (!has_mid && !has_tail) {
                if (exact_bytes > 0) {
                    try_candidate(levels, false, 0);
                }
                continue;
            }
            if (has_mid && !has_tail) {
                if (rem_bytes >= 64) {
                    try_candidate(levels, false, rem_bytes);
                }
                continue;
            }
            if (!has_mid && has_tail) {
                if (exact_bytes > 0 && rem_bytes >= 64) {
                    try_candidate(levels, false, 0);
                }
                continue;
            }

            if (rem_bytes < 128) {
                continue;
            }

            const std::size_t steps = std::min<std::size_t>(12, rem_bytes / 64);
            for (std::size_t s = 1; s < steps; ++s) {
                const std::size_t mid_b = align_up_64((rem_bytes * s) / steps);
                if (mid_b < 64 || (rem_bytes - mid_b) < 64) {
                    continue;
                }
                try_candidate(levels, false, mid_b);
            }
        }

        const StorageLayout final_layout = best_is_flat
            ? StorageLayout::flat(total_bytes)
            : StorageLayout::segmented(total_bytes, exact_bytes, best_mid_bytes);

        return PlanResult{
            .tree = DyadicTraceTree(std::move(best_levels), final_layout),
            .storage_bytes = total_bytes,
            .domain = {},
            .estimate = best_est
        };
    }

    PlanResult DttPlanner::plan_from_sample(
        std::span<const EncodedKey> sample_keys,
        WorkloadProfile base)
    {
        const SampleAnalysis analysis = WorkloadAnalyzer::from_sample(sample_keys, base);
        PlanResult result = plan(analysis.profile);
        return PlanResult{
            .tree = std::move(result.tree),
            .storage_bytes = result.storage_bytes,
            .domain = analysis.domain,
            .estimate = result.estimate
        };
    }

    StorageLayout DttPlanner::scale_layout(
        std::span<const TraceLevel> shared_levels,
        std::size_t expected_elements,
        double bits_per_key,
        double mid_to_tail_ratio)
    {
        const std::size_t n = std::max<std::size_t>(1, expected_elements);
        const auto total_bits = static_cast<std::size_t>(
            std::ceil(static_cast<double>(n) * bits_per_key));
        std::size_t total_bytes = align_up_64(std::max<std::size_t>(64, (total_bits + 7) / 8));

        std::size_t exact_bytes = 0;
        bool has_flat = false;
        bool has_mid = false;
        bool has_tail = false;

        for (const auto& l : shared_levels) {
            if (l.area() == StorageAreaType::Exact) {
                const auto covered_bits = static_cast<std::uint8_t>(64 - l.base_level());
                exact_bytes += (std::size_t{1} << covered_bits) / 8;
            } else if (l.area() == StorageAreaType::None) {
                has_flat = true;
            } else if (l.area() == StorageAreaType::Mid) {
                has_mid = true;
            } else if (l.area() == StorageAreaType::Tail) {
                has_tail = true;
            }
        }

        if (has_flat || (exact_bytes == 0 && !has_mid)) {
            return StorageLayout::flat(total_bytes);
        }

        const std::size_t min_other_bytes = (has_mid && has_tail) ? 128 : ((has_mid || has_tail) ? 64 : 0);
        if (exact_bytes + min_other_bytes > total_bytes) {
            total_bytes = align_up_64(exact_bytes + min_other_bytes);
        }

        const std::size_t rem = total_bytes - exact_bytes;
        if (!has_mid && !has_tail) {
            return StorageLayout::segmented(total_bytes, exact_bytes, 0);
        }
        if (has_mid && !has_tail) {
            return StorageLayout::segmented(total_bytes, exact_bytes, rem);
        }
        if (!has_mid && has_tail) {
            return StorageLayout::segmented(total_bytes, exact_bytes, 0);
        }

        const std::size_t mid_bytes = std::min(
            rem - 64,
            align_up_64(
                static_cast<std::size_t>(rem * mid_to_tail_ratio)));
    return StorageLayout::segmented(total_bytes, exact_bytes, mid_bytes);
    }
}