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

#include "open_bloomrf/configurator/workload.hpp"
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"

namespace open_bloomrf::configurator {

    struct FprEstimate {
        double point_fpr{1.0};
        double range_fpr{1.0};
        double weighted_score{1.0};
    };

    class FprModel {
    public:
        [[nodiscard]] static FprEstimate estimate(
            const DyadicTraceTree& tree,
            const WorkloadProfile& workload) noexcept;
    };

}