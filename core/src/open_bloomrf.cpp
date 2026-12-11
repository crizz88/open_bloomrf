/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */


#include "open_bloomrf/bloomrf.hpp"
#include "open_bloomrf/bloomrf.h"

#include <string_view>
#include <variant>

struct bloomrf_filter {
    std::variant<bloomrf::NumericBloomRF, bloomrf::StringBloomRF> impl;
};

namespace {

    bloomrf::configurator::WorkloadProfile to_profile(const bloomrf_config_t* config) noexcept {
        bloomrf::configurator::WorkloadProfile profile{};
        if (config != nullptr) {
            profile.expected_elements     = config->expected_elements;
            profile.bits_per_key          = config->bits_per_key;
            profile.expected_range_length = config->expected_range_length;
            profile.correlated            = config->correlated;
        }
        return profile;
    }

}

extern "C" {

    bloomrf_filter_t* bloomrf_create(const bloomrf_config_t* config) {
        return new bloomrf_filter{bloomrf::NumericBloomRF::create(to_profile(config))};
    }

    bloomrf_filter_t* bloomrf_create_string(const bloomrf_config_t* config) {
        return new bloomrf_filter{bloomrf::StringBloomRF::create(to_profile(config))};
    }

    void bloomrf_destroy(bloomrf_filter_t* filter) { delete filter; }

    void bloomrf_insert_u64(bloomrf_filter_t* f, uint64_t k) { std::get<bloomrf::NumericBloomRF>(f->impl).insert(k); }
    void bloomrf_insert_i64(bloomrf_filter_t* f, int64_t k)  { std::get<bloomrf::NumericBloomRF>(f->impl).insert(k); }
    void bloomrf_insert_f64(bloomrf_filter_t* f, double k)   { std::get<bloomrf::NumericBloomRF>(f->impl).insert(k); }

    bool bloomrf_contains_u64(const bloomrf_filter_t* f, uint64_t k) { return std::get<bloomrf::NumericBloomRF>(f->impl).contains(k); }
    bool bloomrf_contains_i64(const bloomrf_filter_t* f, int64_t k)  { return std::get<bloomrf::NumericBloomRF>(f->impl).contains(k); }
    bool bloomrf_contains_f64(const bloomrf_filter_t* f, double k)   { return std::get<bloomrf::NumericBloomRF>(f->impl).contains(k); }

    bool bloomrf_contains_range_u64(const bloomrf_filter_t* f, uint64_t lo, uint64_t hi) { return std::get<bloomrf::NumericBloomRF>(f->impl).contains_range(lo, hi); }
    bool bloomrf_contains_range_i64(const bloomrf_filter_t* f, int64_t lo, int64_t hi)   { return std::get<bloomrf::NumericBloomRF>(f->impl).contains_range(lo, hi); }
    bool bloomrf_contains_range_f64(const bloomrf_filter_t* f, double lo, double hi)     { return std::get<bloomrf::NumericBloomRF>(f->impl).contains_range(lo, hi); }

    void bloomrf_insert_str(bloomrf_filter_t* f, const char* key, size_t length) {
        std::get<bloomrf::StringBloomRF>(f->impl).insert(std::string_view{key, length});
    }

    bool bloomrf_contains_str(const bloomrf_filter_t* f, const char* key, size_t length) {
        return std::get<bloomrf::StringBloomRF>(f->impl).contains(std::string_view{key, length});
    }

    bool bloomrf_contains_range_str(
        const bloomrf_filter_t* f,
        const char* lo, size_t lo_length,
        const char* hi, size_t hi_length)
    {
        return std::get<bloomrf::StringBloomRF>(f->impl).contains_range(
            std::string_view{lo, lo_length},
            std::string_view{hi, hi_length});
    }

    size_t bloomrf_memory_bytes(const bloomrf_filter_t* f) {
        if (!f) return 0;
        return std::visit([](const auto& inner) { return inner.memory_bytes(); }, f->impl);
    }

}