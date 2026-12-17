/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */


#include "open_bloomrf/open_bloomrf.hpp"
#include "open_bloomrf/open_bloomrf.h"

#include <string_view>
#include <variant>

struct open_bloomrf_filter {
    std::variant<open_bloomrf::NumericBloomRF, open_bloomrf::StringBloomRF> impl;
};

namespace {

    open_bloomrf::configurator::WorkloadProfile to_profile(const bloomrf_config_t* config) noexcept {
        open_bloomrf::configurator::WorkloadProfile profile{};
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

    open_bloomrf_filter_t* bloomrf_create(const bloomrf_config_t* config) {
        return new open_bloomrf_filter{open_bloomrf::NumericBloomRF::create(to_profile(config))};
    }

    open_bloomrf_filter_t* bloomrf_create_string(const bloomrf_config_t* config) {
        return new open_bloomrf_filter{open_bloomrf::StringBloomRF::create(to_profile(config))};
    }

    void bloomrf_destroy(open_bloomrf_filter_t* filter) { delete filter; }

    void bloomrf_insert_u64(open_bloomrf_filter_t* f, uint64_t k) { std::get<open_bloomrf::NumericBloomRF>(f->impl).insert(k); }
    void bloomrf_insert_i64(open_bloomrf_filter_t* f, int64_t k)  { std::get<open_bloomrf::NumericBloomRF>(f->impl).insert(k); }
    void bloomrf_insert_f64(open_bloomrf_filter_t* f, double k)   { std::get<open_bloomrf::NumericBloomRF>(f->impl).insert(k); }

    bool bloomrf_contains_u64(const open_bloomrf_filter_t* f, uint64_t k) { return std::get<open_bloomrf::NumericBloomRF>(f->impl).contains(k); }
    bool bloomrf_contains_i64(const open_bloomrf_filter_t* f, int64_t k)  { return std::get<open_bloomrf::NumericBloomRF>(f->impl).contains(k); }
    bool bloomrf_contains_f64(const open_bloomrf_filter_t* f, double k)   { return std::get<open_bloomrf::NumericBloomRF>(f->impl).contains(k); }

    bool bloomrf_contains_range_u64(const open_bloomrf_filter_t* f, uint64_t lo, uint64_t hi) { return std::get<open_bloomrf::NumericBloomRF>(f->impl).contains_range(lo, hi); }
    bool bloomrf_contains_range_i64(const open_bloomrf_filter_t* f, int64_t lo, int64_t hi)   { return std::get<open_bloomrf::NumericBloomRF>(f->impl).contains_range(lo, hi); }
    bool bloomrf_contains_range_f64(const open_bloomrf_filter_t* f, double lo, double hi)     { return std::get<open_bloomrf::NumericBloomRF>(f->impl).contains_range(lo, hi); }

    void bloomrf_insert_str(open_bloomrf_filter_t* f, const char* key, size_t length) {
        std::get<open_bloomrf::StringBloomRF>(f->impl).insert(std::string_view{key, length});
    }

    bool bloomrf_contains_str(const open_bloomrf_filter_t* f, const char* key, size_t length) {
        return std::get<open_bloomrf::StringBloomRF>(f->impl).contains(std::string_view{key, length});
    }

    bool bloomrf_contains_range_str(
        const open_bloomrf_filter_t* f,
        const char* lo, size_t lo_length,
        const char* hi, size_t hi_length)
    {
        return std::get<open_bloomrf::StringBloomRF>(f->impl).contains_range(
            std::string_view{lo, lo_length},
            std::string_view{hi, hi_length});
    }

    size_t bloomrf_memory_bytes(const open_bloomrf_filter_t* f) {
        if (!f) return 0;
        return std::visit([](const auto& inner) { return inner.memory_bytes(); }, f->impl);
    }

    size_t bloomrf_serialize(const open_bloomrf_filter_t* f, uint8_t* out_buf, size_t buf_capacity) {
        if (!f) return 0;
        const auto bytes = std::visit([](const auto& inner) { return inner.serialize(); }, f->impl);
        if (out_buf != nullptr && buf_capacity >= bytes.size()) {
            std::memcpy(out_buf, bytes.data(), bytes.size());
        }
        return bytes.size();
    }

    open_bloomrf_filter_t* bloomrf_deserialize(const uint8_t* data, size_t length, bool is_string) {
        if (!data || length == 0) return nullptr;
        const std::span<const uint8_t> span{data, length};
        if (is_string) {
            return new open_bloomrf_filter{open_bloomrf::StringBloomRF::deserialize(span)};
        }
        return new open_bloomrf_filter{open_bloomrf::NumericBloomRF::deserialize(span)};
    }

    open_bloomrf_filter_t* bloomrf_from_mmap(const uint8_t* data, size_t length, bool is_string) {
        if (!data || length == 0) return nullptr;
        const std::span<const uint8_t> span{data, length};
        if (is_string) {
            return new open_bloomrf_filter{open_bloomrf::StringBloomRF::from_mmap(span)};
        }
        return new open_bloomrf_filter{open_bloomrf::NumericBloomRF::from_mmap(span)};
    }

}