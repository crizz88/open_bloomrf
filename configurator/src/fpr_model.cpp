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

#include "open_bloomrf/configurator/fpr_model.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace open_bloomrf::configurator {

FprEstimate FprModel::estimate(
    const DyadicTraceTree& tree,
    const WorkloadProfile& workload) noexcept
{
    const std::size_t n = std::max<std::size_t>(1, workload.expected_elements);
    const auto& levels = tree.levels();
    if (levels.empty()) {
        return {};
    }

    const auto range_bits = static_cast<std::uint8_t>(
        std::bit_width(std::max<std::size_t>(1, workload.expected_range_length)));
    const std::uint8_t cluster_floor = std::max<std::uint8_t>(16, range_bits + 2);

    auto total_k_for_area = [&](StorageAreaType area) noexcept -> std::size_t {
        std::size_t sum = 0;
        for (const auto& l : levels) {
            if (l.area() == area) {
                sum += l.hash_functions();
            }
        }
        return sum;
    };

    auto fill_rate = [&](StorageAreaType area, std::uint8_t base_lvl) noexcept -> double {
        const std::size_t total_k = total_k_for_area(area);
        std::size_t area_bits = 0;
        for (std::size_t i = 0; i < levels.size(); ++i) {
            if (levels[i].area() == area) {
                area_bits = tree.region_for(i).byte_length() * 8;
                break;
            }
        }
        if (area_bits == 0 || total_k == 0) {
            return 1.0;
        }

        const double corr_factor = !workload.correlated
            ? 1.0
            : ((base_lvl < cluster_floor) ? 0.22 : 0.45);
        const double eff_bits = static_cast<double>(area_bits) * corr_factor;
        const double effective_load = static_cast<double>(n * total_k) * 1.35;
        return 1.0 - std::exp(-effective_load / eff_bits);

    };

    double tp = 1.0;
    double tn = 0.0;
    double fp = 0.0;
    double range_fpr = 1.0;

    for (std::size_t i = 0; i < levels.size(); ++i) {
        const auto& l = levels[i];
        const double b = fill_rate(l.area(), l.base_level());

        for (std::uint8_t step = 0; step < l.levels_handled(); ++step) {
            const std::uint8_t rem_in_layer = l.levels_handled() - step - 1;
            const std::uint8_t cur_bit = l.base_level() + rem_in_layer;

            auto nbits = static_cast<double>(std::size_t{1} << rem_in_layer);
            if (cur_bit == range_bits && range_bits > 0) {
                nbits *= 2.0;
            }
            const double p_bit_hit = std::pow(b, l.hash_functions());
            double p1 = 1.0 - std::pow(1.0 - p_bit_hit, nbits);

            const double fp_cand = 2.0 * fp + tp;
            const std::uint8_t shift = (workload.active_key_bits > cur_bit)
                ? (workload.active_key_bits - cur_bit)
                : 0;
            const double universe = (shift < 63)
                ? static_cast<double>(std::size_t{1} << shift)
                : static_cast<double>(n);

            tp = std::min(universe, static_cast<double>(n));
            tn = 2.0 * tn + (1.0 - p1) * fp_cand;
            fp = p1 * fp_cand;

            if (cur_bit == range_bits) {
                range_fpr = (tn + fp > 0.0) ? (fp / (tn + fp)) : 1.0;
            }
        }
    }

    const double point_fpr = (tn + fp > 0.0) ? (fp / (tn + fp)) : 1.0;
    if (workload.expected_range_length <= 1) {
        range_fpr = point_fpr;
    } else if (workload.correlated) {
        const double span_factor = 1.0 + 0.12 * static_cast<double>(range_bits);
        range_fpr = std::min(0.95, 1.0 - std::pow(1.0 - range_fpr, span_factor));
    }

    const double score = std::sqrt(
        range_fpr * range_fpr + workload.point_weight * point_fpr * point_fpr);

    return {
        .point_fpr = point_fpr,
        .range_fpr = range_fpr,
        .weighted_score = score
    };
}

}
