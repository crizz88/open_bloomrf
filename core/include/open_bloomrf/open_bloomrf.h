/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct open_bloomrf_filter open_bloomrf_filter_t;

typedef struct bloomrf_config {
 size_t expected_elements;
 double bits_per_key;
 size_t expected_range_length;
 bool   correlated;
} bloomrf_config_t;

open_bloomrf_filter_t* bloomrf_create(const bloomrf_config_t* config);
open_bloomrf_filter_t* bloomrf_create_string(const bloomrf_config_t* config);
void bloomrf_destroy(open_bloomrf_filter_t* filter);

void bloomrf_insert_u64(open_bloomrf_filter_t* filter, uint64_t key);
void bloomrf_insert_i64(open_bloomrf_filter_t* filter, int64_t key);
void bloomrf_insert_f64(open_bloomrf_filter_t* filter, double key);
void bloomrf_insert_str(open_bloomrf_filter_t* filter, const char* key, size_t length);

bool bloomrf_contains_u64(const open_bloomrf_filter_t* filter, uint64_t key);
bool bloomrf_contains_i64(const open_bloomrf_filter_t* filter, int64_t key);
bool bloomrf_contains_f64(const open_bloomrf_filter_t* filter, double key);
bool bloomrf_contains_str(const open_bloomrf_filter_t* filter, const char* key, size_t length);

bool bloomrf_contains_range_u64(const open_bloomrf_filter_t* filter, uint64_t lo, uint64_t hi);
bool bloomrf_contains_range_i64(const open_bloomrf_filter_t* filter, int64_t lo, int64_t hi);
bool bloomrf_contains_range_f64(const open_bloomrf_filter_t* filter, double lo, double hi);
bool bloomrf_contains_range_str(const open_bloomrf_filter_t* filter, const char* lo, size_t lo_length, const char* hi, size_t hi_length);

size_t bloomrf_memory_bytes(const open_bloomrf_filter_t* filter);

size_t bloomrf_serialize(const open_bloomrf_filter_t* filter, uint8_t* out_buf, size_t buf_capacity);
open_bloomrf_filter_t* bloomrf_deserialize(const uint8_t* data, size_t length, bool is_string);
open_bloomrf_filter_t* bloomrf_from_mmap(const uint8_t* data, size_t length, bool is_string);

#ifdef __cplusplus
}
#endif