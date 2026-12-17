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

#include <benchmark/benchmark.h>

#include <algorithm>
#include <random>
#include <vector>

#include "open_bloomrf/open_bloomrf.hpp"

using namespace open_bloomrf;

namespace {

struct Dataset {
    std::vector<std::uint64_t> keys;
    std::vector<std::uint64_t> miss_points;
};

const Dataset& get_uniform_dataset(std::size_t n = 1'000'000) {
    static const Dataset ds = [n] {
        std::mt19937_64 rng(42);
        std::uniform_int_distribution<std::uint64_t> dist(0, ~std::uint64_t{0});

        Dataset d;
        d.keys.reserve(n);
        for (std::size_t i = 0; i < n; ++i) {
            d.keys.push_back(dist(rng));
        }
        std::sort(d.keys.begin(), d.keys.end());
        d.keys.erase(std::unique(d.keys.begin(), d.keys.end()), d.keys.end());

        d.miss_points.reserve(100'000);
        while (d.miss_points.size() < 100'000) {
            const std::uint64_t q = dist(rng);
            if (!std::binary_search(d.keys.begin(), d.keys.end(), q)) {
                d.miss_points.push_back(q);
            }
        }
        return d;
    }();
    return ds;
}

Dataset make_correlated_dataset(std::size_t n, std::uint64_t range_len) {
    std::mt19937_64 rng(99);
    const std::uint64_t max_u64 = ~std::uint64_t{0};

    const std::uint64_t total_cluster_budget = max_u64 / 4;
    const std::uint64_t min_space_per_key = std::max<std::uint64_t>(200, range_len * 40);
    const std::size_t max_clusters = std::max<std::size_t>(8, n / 40);
    const std::size_t num_clusters = std::clamp<std::size_t>(
        static_cast<std::size_t>(total_cluster_budget / std::max<std::uint64_t>(1, n * min_space_per_key)),
        8,
        max_clusters);

    const std::size_t keys_per_cluster = std::max<std::size_t>(1, n / num_clusters);
    const std::uint64_t cluster_width = std::min<std::uint64_t>(
        total_cluster_budget / num_clusters,
        keys_per_cluster * min_space_per_key);

    std::uniform_int_distribution<std::uint64_t> center_dist(0, max_u64 - cluster_width);
    std::uniform_int_distribution<std::uint64_t> jitter_dist(0, cluster_width);

    std::vector<std::uint64_t> centers(num_clusters);
    for (auto& c : centers) {
        c = center_dist(rng);
    }

    Dataset d;
    d.keys.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        d.keys.push_back(centers[i % num_clusters] + jitter_dist(rng));
    }
    std::sort(d.keys.begin(), d.keys.end());
    d.keys.erase(std::unique(d.keys.begin(), d.keys.end()), d.keys.end());
    return d;
}

std::vector<std::size_t> collect_valid_gaps(
    const std::vector<std::uint64_t>& sorted_keys,
    std::uint64_t range_len)
{
    std::vector<std::size_t> gaps;
    for (std::size_t i = 0; i + 1 < sorted_keys.size(); ++i) {
        if (sorted_keys[i + 1] > sorted_keys[i] + 1 &&
            (sorted_keys[i + 1] - sorted_keys[i] - 1) >= range_len) {
            gaps.push_back(i);
            }
    }
    return gaps;
}

// -----------------------------------------------------------------------------
// 1. Insert Throughput (Single-Thread & Multi-Thread Atomic)
// -----------------------------------------------------------------------------
void BM_Insert(benchmark::State& state) {
    const auto& ds = get_uniform_dataset();
    const configurator::WorkloadProfile profile{
        .expected_elements = ds.keys.size(),
        .bits_per_key = static_cast<double>(state.range(0)),
        .expected_range_length = 16
    };

    for (auto _ : state) {
        auto filter = NumericBloomRF::create(profile);
        for (const auto k : ds.keys) {
            filter.insert(k);
        }
        const auto* storage_ptr = &filter.storage().block(0);
        benchmark::DoNotOptimize(storage_ptr);
    }
    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations() * ds.keys.size()));
}


void BM_InsertAtomic(benchmark::State& state) {
    const auto& ds = get_uniform_dataset();
    static NumericBloomRF* shared_filter = nullptr;

    if (state.thread_index() == 0) {
        shared_filter = new NumericBloomRF(NumericBloomRF::create({
            .expected_elements = ds.keys.size(),
            .bits_per_key = 12.0,
            .expected_range_length = 16
        }));
    }

    const std::size_t chunk = ds.keys.size() / static_cast<std::size_t>(state.threads());
    const std::size_t begin = static_cast<std::size_t>(state.thread_index()) * chunk;
    const std::size_t end   = (state.thread_index() + 1 == state.threads()) ? ds.keys.size() : begin + chunk;

    for (auto _ : state) {
        for (std::size_t i = begin; i < end; ++i) {
            shared_filter->insert_atomic(ds.keys[i]);
        }
    }

    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations() * (end - begin)));

    if (state.thread_index() == 0) {
        delete shared_filter;
        shared_filter = nullptr;
    }
}


// -----------------------------------------------------------------------------
// 2. Point-Lookup Throughput & FPR
// -----------------------------------------------------------------------------
void BM_PointContains_Miss(benchmark::State& state) {
    const auto& ds = get_uniform_dataset();
    const auto plan = configurator::DttPlanner::plan({
        .expected_elements = ds.keys.size(),
        .bits_per_key = static_cast<double>(state.range(0)),
        .expected_range_length = 1
    });
    const double est_fpr = plan.estimate.point_fpr;
    auto filter = NumericBloomRF::from_plan(std::move(plan));

    for (const auto k : ds.keys) {
        filter.insert(k);
    }

    std::size_t idx = 0;
    std::size_t false_positives = 0;
    for (auto _ : state) {
        bool hit = filter.contains(ds.miss_points[idx]);
        false_positives += static_cast<std::size_t>(hit);
        benchmark::DoNotOptimize(hit);
        if (++idx == ds.miss_points.size()) idx = 0;
    }

    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations()));
    state.counters["emp_fpr"] = static_cast<double>(false_positives) / static_cast<double>(state.iterations());
    state.counters["est_fpr"] = est_fpr;
}

// -----------------------------------------------------------------------------
// 3. Range-Lookup Throughput & FPR (Policies: Lazy vs. Strict vs. PaperModel)
// -----------------------------------------------------------------------------
template <RangeQueryPolicy Policy>
void BM_RangeContains_Miss(benchmark::State& state) {
    const bool correlated = state.range(3) != 0;
    const auto range_len = static_cast<std::uint64_t>(state.range(1));
    const auto& ds = correlated ? make_correlated_dataset(state.range(2), range_len)
        : get_uniform_dataset(state.range(2));

    const auto plan = configurator::DttPlanner::plan({
        .expected_elements = ds.keys.size(),
        .bits_per_key = static_cast<double>(state.range(0)),
        .expected_range_length = range_len,
        .correlated = state.range(3) != 0
    });
    const double est_fpr = plan.estimate.range_fpr;
    auto filter = NumericBloomRF::from_plan(std::move(plan));
    for (const auto k : ds.keys) {
        filter.insert(k);
    }

    std::mt19937_64 rng(1337);
    const auto valid_gaps = collect_valid_gaps(ds.keys, range_len);
    std::uniform_int_distribution<std::size_t> gap_pick(0, valid_gaps.size() - 1);
    std::vector<std::pair<std::uint64_t, std::uint64_t>> queries(50'000);
    for (auto& q : queries) {
        const std::size_t idx = valid_gaps[gap_pick(rng)];
        const std::uint64_t lo_min = ds.keys[idx] + 1;
        const std::uint64_t lo_max = ds.keys[idx + 1] - range_len;
        std::uniform_int_distribution<std::uint64_t> pos_dist(lo_min, lo_max);
        const std::uint64_t lo = pos_dist(rng);
        q = {lo, lo + range_len - 1};
    }

    std::size_t idx = 0;
    std::size_t false_positives = 0;
    for (auto _ : state) {
        const auto [lo, hi] = queries[idx];
        bool hit = filter.contains_range<Policy>(lo, hi);
        false_positives += static_cast<std::size_t>(hit);
        benchmark::DoNotOptimize(hit);
        if (++idx == queries.size()) idx = 0;
    }

#ifndef NDEBUG
    for (auto k : ds.keys)
        assert(filter.contains(k) && filter.contains_range(k - 5, k + 5));
#endif

    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations()));
    state.counters["emp_fpr"] = static_cast<double>(false_positives) / static_cast<double>(state.iterations());
    state.counters["est_fpr"] = est_fpr;
}


BENCHMARK(BM_Insert)->Arg(12)->Arg(16);
BENCHMARK(BM_InsertAtomic)->Threads(1)->Threads(4)->Threads(8)->UseRealTime();
BENCHMARK(BM_PointContains_Miss)->Arg(10)->Arg(12)->Arg(16);

BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::Lazy)
    ->Args({12, 16, 2'000, false})
     ->Args({12, 256, 2'000, false})
     ->Args({12, 4096, 2'000, false})
     ->Args({16, 256, 2'000, false})
     ->Args({22, 2, 2'000, true});



BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::Strict)
    ->Args({12, 16, 2'000, false})
    ->Args({12, 256, 2'000, false})
    ->Args({12, 4096, 2'000, false})
    ->Args({16, 256, 2'000, false})
    ->Args({22, 2, 2'000, true});

BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::PaperModel)
    ->Args({12, 16, 2'000, false})
    ->Args({12, 256, 2'000, false})
    ->Args({12, 4096, 2'000, false})
    ->Args({16, 256, 2'000, false})
    ->Args({22, 2, 2'000, true});

    bool correlated = false;
    auto bpk = 12;
    auto keys = 1'000;
    BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::Lazy)
        ->Args({bpk, 2, keys, correlated})
        ->Args({bpk, 4, keys, correlated})
        ->Args({bpk, 8, keys, correlated})
        ->Args({bpk, 16, keys, correlated})
        ->Args({bpk, 32, keys, correlated})
        ->Args({bpk, 64, keys, correlated})
        ->Args({bpk, 100, keys, correlated})
        ->Args({bpk, 128, keys, correlated})
        ->Args({bpk, 256, keys, correlated})
        ->Args({bpk, 512, keys, correlated})
        ->Args({bpk, 1'000, keys, correlated})
        ->Args({bpk, 10'000, keys, correlated})
        ->Args({bpk, 100'000, keys, correlated})
        ->Args({bpk, 1'000'000, keys, correlated})
        ->Args({bpk, 10'000'000, keys, correlated})
        ->Args({bpk, 100'000'000, keys, correlated})
        ->Args({bpk, 1'000'000'000, keys, correlated})
        ->Args({bpk, 10'000'000'000, keys, correlated})
        ->Args({bpk, 100'000'000'000, keys, correlated});

}

BENCHMARK_MAIN();