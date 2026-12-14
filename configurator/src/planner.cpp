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

namespace open_bloomrf::configurator {
    namespace {

        constexpr std::size_t align_up_64(std::size_t b) noexcept { return (b + 63) & ~std::size_t{63}; }

        struct TemplateSpec { std::uint8_t mid_h, mid_k, tail_h, tail_k; };

        std::vector<TraceLevel> build_levels(
            std::uint8_t exact_base, bool use_exact, std::uint8_t top_bit,
            std::uint8_t range_bit, bool correlated,
            const TemplateSpec& tpl, std::size_t max_probes, bool flat) {

            std::vector<TraceLevel> levels;
            std::uint8_t cursor = top_bit;
            if (use_exact && exact_base < cursor) {
                const auto cov = static_cast<std::uint8_t>(cursor - exact_base);
                cursor = exact_base;
                levels.emplace_back(std::min<std::uint8_t>(10, cov), 1, cursor, StorageAreaType::Exact);
            }


            const auto base_tail = correlated
                ? static_cast<std::uint8_t>((cursor * 2) / 3)
                : static_cast<std::uint8_t>(cursor / 3);
            const auto tail_target = std::min<std::uint8_t>(
                cursor, std::max<std::uint8_t>(base_tail, range_bit));

            const std::size_t min_tail_probes = (tail_target > 0)
                ? std::max<std::size_t>(2, (tail_target + 9) / 10)
                : 0;

            const std::uint8_t mid_span = (cursor > tail_target) ? (cursor - tail_target) : 0;
            const std::size_t mid_layers = (mid_span >= tpl.mid_h) ? (mid_span / tpl.mid_h) : 0;
            const std::size_t mid_probe_budget = (max_probes > min_tail_probes) ? (max_probes - min_tail_probes) : 0;
            const auto effective_mid_k = (mid_layers > 0 && mid_probe_budget > 0)
                ? std::clamp<std::uint8_t>(static_cast<std::uint8_t>(mid_probe_budget / mid_layers), tpl.mid_k, 8)
                : tpl.mid_k;


            std::size_t used = 0;
            while (cursor > tail_target && cursor >= tpl.mid_h && (used + effective_mid_k + min_tail_probes) <= max_probes) {
                cursor -= tpl.mid_h;
                levels.emplace_back(tpl.mid_h, effective_mid_k, cursor, flat ? StorageAreaType::None : StorageAreaType::Mid);
                used += effective_mid_k;
            }
            while (cursor > 0) {
                const std::size_t rem_layers = std::max<std::size_t>(
                    1, (max_probes > used) ? ((max_probes - used) / tpl.tail_k) : 1);
                const auto need = static_cast<std::uint8_t>((cursor + rem_layers - 1) / rem_layers);
                const auto h = std::min<std::uint8_t>(cursor, std::clamp<std::uint8_t>(need, tpl.tail_h, 10));
                cursor -= h;
                levels.emplace_back(h, tpl.tail_k, cursor, flat ? StorageAreaType::None : StorageAreaType::Tail);
                used += tpl.tail_k;
            }
            return levels;
        }

    }

    PlanResult DttPlanner::plan(const WorkloadProfile& w) {
        const std::size_t n = std::max<std::size_t>(1, w.expected_elements);
        const std::size_t total_bytes = align_up_64(std::max<std::size_t>(
            64, (static_cast<std::size_t>(std::ceil(n * w.bits_per_key)) + 7) / 8));
        const std::uint8_t top_bit = std::clamp<std::uint8_t>(w.active_key_bits, 8, 64);
        const std::size_t max_probes = std::max<std::size_t>(5, static_cast<std::size_t>(std::llround(w.bits_per_key * 0.72)));

        const double cap = w.correlated ? std::min(w.max_exact_ratio, 0.35) : w.max_exact_ratio;
        const auto max_exact_bits = static_cast<std::size_t>((total_bytes * 8) * cap);
        const auto range_bit = static_cast<std::uint8_t>(
            std::bit_width(std::max<std::size_t>(1, w.expected_range_length)));

        WorkloadProfile eval_profile = w;
        if (range_bit >= 24) {
            eval_profile.point_weight *= 0.25;
        }

        const std::uint8_t max_exact_cov = (range_bit >= 16) ? 26 : 24;

        std::uint8_t exact_cov = (max_exact_bits >= 512)
            ? std::clamp<std::uint8_t>(static_cast<std::uint8_t>(std::bit_width(max_exact_bits) - 1), 9, max_exact_cov)
            : 0;

        const auto exact_base = static_cast<std::uint8_t>(64 - exact_cov);
        const std::size_t exact_cand = (exact_cov >= 9) ? (std::size_t{1} << (exact_cov - 3)) : 0;
        const std::size_t min_hashed_bytes = (n * max_probes * 3) / 16;
        const bool use_exact = !eval_profile.correlated && (exact_cov >= 9) && (exact_base < top_bit) && (exact_cand + min_hashed_bytes <= total_bytes);
        const std::size_t exact_bytes = use_exact ? exact_cand : 0;

        constexpr std::array<TemplateSpec, 8> tpls{{
            {4, 1, 7, 1},  // Standard Point-optimized
            {3, 2, 7, 1},  // Balanced
            {3, 3, 7, 1},  // Range-Pruning
            {2, 4, 9, 1},  // Long-Range Heavy
            {1, 3, 9, 1},  // Huge-Range
            {4, 1, 5, 2},  // Clustered
            {3, 2, 6, 2},  // Clustered
            {3, 2, 10, 2}  // Massive BPK
        }};
        auto best_levels = build_levels(0, false, top_bit, range_bit, eval_profile.correlated, tpls[0], max_probes, true);
        std::size_t best_mid = 0;
        bool best_flat = true;
        FprEstimate best_est{.weighted_score = std::numeric_limits<double>::infinity()};

        auto try_cand = [&](const std::vector<TraceLevel>& lvls, bool flat, std::size_t mid_b) {
            const auto layout = flat ? StorageLayout::flat(total_bytes) : StorageLayout::segmented(total_bytes, exact_bytes, mid_b);
            const DyadicTraceTree tree(lvls, layout);
            const auto est = FprModel::estimate(tree, eval_profile);
            if (std::isfinite(est.weighted_score) && est.weighted_score <= best_est.weighted_score) {
                best_levels = lvls; best_mid = mid_b; best_flat = flat; best_est = est;
            }
        };

        for (const auto& t : tpls) try_cand(build_levels(0, false, top_bit, range_bit, eval_profile.correlated, t, max_probes, true), true, 0);

        for (std::array exact_candidates{exact_cov, static_cast<std::uint8_t>(exact_cov > 9 ? exact_cov - 1 : 0)}; const std::uint8_t cand_cov : exact_candidates) {
            if (cand_cov == 0 && exact_cov != 0) continue;
            const auto cand_exact_base = static_cast<std::uint8_t>(64 - cand_cov);
            const std::size_t cand_exact_cand = (cand_cov >= 9) ? (std::size_t{1} << (cand_cov - 3)) : 0;
            const bool cand_use_exact = !eval_profile.correlated && (cand_cov >= 9) && (exact_base < top_bit) && (exact_cand + min_hashed_bytes <= total_bytes);
            const std::size_t cand_exact_bytes = cand_use_exact ? cand_exact_cand : 0;

            const std::size_t rem_bytes = total_bytes - cand_exact_bytes;
            for (const auto& t : tpls) {
                auto lvls = build_levels(cand_exact_base, cand_use_exact, top_bit, range_bit, eval_profile.correlated, t, max_probes, false);
                std::size_t mid_k = 0, tail_k = 0;
                for (const auto& l : lvls) {
                    if (l.area() == StorageAreaType::Mid) mid_k += l.hash_functions();
                    else if (l.area() == StorageAreaType::Tail) tail_k += l.hash_functions();
                }
                if (mid_k == 0 && tail_k == 0) { if (cand_exact_bytes > 0) try_cand(lvls, false, 0); continue; }
                if (mid_k > 0 && tail_k == 0) { if (rem_bytes >= 64) try_cand(lvls, false, rem_bytes); continue; }
                if (mid_k == 0 && tail_k > 0) { if (cand_exact_bytes > 0 && rem_bytes >= 64) try_cand(lvls, false, 0); continue; }

                const std::size_t min_mid  = std::max<std::size_t>(64, align_up_64((n * mid_k) / 8));
                const std::size_t min_tail = std::max<std::size_t>(64, align_up_64((n * tail_k) / 8));

                if (rem_bytes < min_mid + min_tail) continue;

                const std::size_t steps = std::min<std::size_t>(12, rem_bytes / 64);
                for (std::size_t s = 1; s < steps; ++s) {
                    const std::size_t mid_b = align_up_64((rem_bytes * s) / steps);
                    if (mid_b >= min_mid && (rem_bytes - mid_b) >= min_tail) try_cand(lvls, false, mid_b);
                }
            }
        }

        const auto final_layout = best_flat ? StorageLayout::flat(total_bytes) : StorageLayout::segmented(total_bytes, exact_bytes, best_mid);
        return {DyadicTraceTree(std::move(best_levels), final_layout), total_bytes, {}, best_est};
    }

    PlanResult DttPlanner::plan_from_sample(const std::span<const EncodedKey> keys, const WorkloadProfile &base) {
        const auto a = WorkloadAnalyzer::from_sample(keys, base);
        auto r = plan(a.profile);
        return {std::move(r.tree), r.storage_bytes, a.domain, r.estimate};
    }

    StorageLayout DttPlanner::scale_layout(std::span<const TraceLevel> lvls, std::size_t elems, double bpk, double ratio) {
        const std::size_t n = std::max<std::size_t>(1, elems);
        std::size_t total_bytes = align_up_64(std::max<std::size_t>(64, (static_cast<std::size_t>(std::ceil(n * bpk)) + 7) / 8));
        std::size_t exact_bytes = 0;
        bool flat = false, mid = false, tail = false;
        for (const auto& l : lvls) {
            if (l.area() == StorageAreaType::Exact) exact_bytes += (std::size_t{1} << (64 - l.base_level())) / 8;
            else if (l.area() == StorageAreaType::None) flat = true;
            else if (l.area() == StorageAreaType::Mid) mid = true;
            else if (l.area() == StorageAreaType::Tail) tail = true;
        }
        if (flat || (exact_bytes == 0 && !mid)) return StorageLayout::flat(total_bytes);
        const std::size_t min_other = (mid && tail) ? 128 : ((mid || tail) ? 64 : 0);
        if (exact_bytes + min_other > total_bytes) total_bytes = align_up_64(exact_bytes + min_other);
        const std::size_t rem = total_bytes - exact_bytes;
        if (!mid) return StorageLayout::segmented(total_bytes, exact_bytes, 0);
        if (!tail) return StorageLayout::segmented(total_bytes, exact_bytes, rem);
        return StorageLayout::segmented(total_bytes, exact_bytes, std::min(rem - 64, align_up_64(static_cast<std::size_t>(rem * ratio))));
    }
}