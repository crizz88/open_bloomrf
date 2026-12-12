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

const Dataset& get_uniform_dataset(std::size_t n = 200'000) {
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

// Erzeugt eine garantiert leere Range [lo, hi] der Breite `range_len` in einer Lücke zwischen den Keys
std::pair<std::uint64_t, std::uint64_t> make_empty_range(
    const std::vector<std::uint64_t>& sorted_keys,
    std::uint64_t range_len,
    std::mt19937_64& rng)
{
    std::uniform_int_distribution<std::size_t> idx_dist(0, sorted_keys.size() - 2);
    for (int tries = 0; tries < 64; ++tries) {
        const std::size_t idx = idx_dist(rng);
        const std::uint64_t gap_start = sorted_keys[idx] + 1;
        const std::uint64_t gap_end   = sorted_keys[idx + 1] - 1;
        if (gap_end >= gap_start && (gap_end - gap_start) >= range_len) {
            std::uniform_int_distribution<std::uint64_t> pos_dist(gap_start, gap_end - range_len);
            const std::uint64_t lo = pos_dist(rng);
            return {lo, lo + range_len - 1};
        }
    }
    return {sorted_keys.back() + 100, sorted_keys.back() + 100 + range_len - 1};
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
        benchmark::DoNotOptimize(filter.storage());
    }
    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations() * ds.keys.size()));
}
BENCHMARK(BM_Insert)->Arg(12)->Arg(16);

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
BENCHMARK(BM_InsertAtomic)->Threads(1)->Threads(4)->Threads(8)->UseRealTime();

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
        const bool hit = filter.contains(ds.miss_points[idx]);
        false_positives += static_cast<std::size_t>(hit);
        benchmark::DoNotOptimize(hit);
        if (++idx == ds.miss_points.size()) idx = 0;
    }

    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations()));
    state.counters["emp_fpr"] = static_cast<double>(false_positives) / static_cast<double>(state.iterations());
    state.counters["est_fpr"] = est_fpr;
}
BENCHMARK(BM_PointContains_Miss)->Arg(10)->Arg(12)->Arg(16);

// -----------------------------------------------------------------------------
// 3. Range-Lookup Throughput & FPR (Policies: Lazy vs. Strict vs. PaperModel)
// -----------------------------------------------------------------------------
template <RangeQueryPolicy Policy>
void BM_RangeContains_Miss(benchmark::State& state) {
    const auto& ds = get_uniform_dataset();
    const auto range_len = static_cast<std::uint64_t>(state.range(1));

    const auto plan = configurator::DttPlanner::plan({
        .expected_elements = ds.keys.size(),
        .bits_per_key = static_cast<double>(state.range(0)),
        .expected_range_length = range_len
    });
    const double est_fpr = plan.estimate.range_fpr;
    auto filter = NumericBloomRF::from_plan(std::move(plan));
    for (const auto k : ds.keys) {
        filter.insert(k);
    }

    std::mt19937_64 rng(1337);
    std::vector<std::pair<std::uint64_t, std::uint64_t>> queries(50'000);
    for (auto& q : queries) {
        q = make_empty_range(ds.keys, range_len, rng);
    }

    std::size_t idx = 0;
    std::size_t false_positives = 0;
    for (auto _ : state) {
        const auto [lo, hi] = queries[idx];
        const bool hit = filter.contains_range<Policy>(lo, hi);
        false_positives += static_cast<std::size_t>(hit);
        benchmark::DoNotOptimize(hit);
        if (++idx == queries.size()) idx = 0;
    }

    for (auto k : ds.keys)
        assert(filter.contains(k) && filter.contains_range(k - 5, k + 5));

    state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations()));
    state.counters["emp_fpr"] = static_cast<double>(false_positives) / static_cast<double>(state.iterations());
    state.counters["est_fpr"] = est_fpr;
}

BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::Lazy)
    ->Args({12, 16})
    ->Args({12, 256})
    ->Args({12, 4096})
    ->Args({16, 256});

BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::Strict)
    ->Args({12, 16})
    ->Args({12, 256})
    ->Args({12, 4096})
    ->Args({16, 256});

BENCHMARK_TEMPLATE(BM_RangeContains_Miss, RangeQueryPolicy::PaperModel)
    ->Args({12, 16})
    ->Args({12, 256})
    ->Args({12, 4096})
    ->Args({16, 256});

} // namespace

BENCHMARK_MAIN();