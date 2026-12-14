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

#include <cstddef>
#include <span>

#include "open_bloomrf/access/encoded_key.hpp"
#include "open_bloomrf/configurator/fpr_model.hpp"
#include "open_bloomrf/configurator/workload.hpp"
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"
#include "open_bloomrf/dyadic/trace_level.hpp"
#include "open_bloomrf/storage/storage_layout.hpp"

namespace open_bloomrf::configurator {

    struct PlanResult {
        DyadicTraceTree tree;
        std::size_t     storage_bytes{0};
        KeyDomain       domain{};
        FprEstimate     estimate{};
    };

    class DttPlanner {
    public:
        [[nodiscard]] static PlanResult plan(const WorkloadProfile& workload);

        [[nodiscard]] static PlanResult plan_from_sample(
            std::span<const EncodedKey> sample_keys,
            const WorkloadProfile &base = {});

        [[nodiscard]] static StorageLayout scale_layout(
            std::span<const TraceLevel> shared_levels,
            std::size_t expected_elements,
            double bits_per_key,
            double mid_to_tail_ratio = 0.45);
    };

}