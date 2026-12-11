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

typedef struct bloomrf_filter bloomrf_filter_t;

typedef struct bloomrf_config {
 size_t expected_elements;
 double bits_per_key;
 size_t expected_range_length;
 bool   correlated;
} bloomrf_config_t;

bloomrf_filter_t* bloomrf_create(const bloomrf_config_t* config);
bloomrf_filter_t* bloomrf_create_string(const bloomrf_config_t* config);
void bloomrf_destroy(bloomrf_filter_t* filter);

void bloomrf_insert_u64(bloomrf_filter_t* filter, uint64_t key);
void bloomrf_insert_i64(bloomrf_filter_t* filter, int64_t key);
void bloomrf_insert_f64(bloomrf_filter_t* filter, double key);
void bloomrf_insert_str(bloomrf_filter_t* filter, const char* key, size_t length);

bool bloomrf_contains_u64(const bloomrf_filter_t* filter, uint64_t key);
bool bloomrf_contains_i64(const bloomrf_filter_t* filter, int64_t key);
bool bloomrf_contains_f64(const bloomrf_filter_t* filter, double key);
bool bloomrf_contains_str(const bloomrf_filter_t* filter, const char* key, size_t length);

bool bloomrf_contains_range_u64(const bloomrf_filter_t* filter, uint64_t lo, uint64_t hi);
bool bloomrf_contains_range_i64(const bloomrf_filter_t* filter, int64_t lo, int64_t hi);
bool bloomrf_contains_range_f64(const bloomrf_filter_t* filter, double lo, double hi);
bool bloomrf_contains_range_str(const bloomrf_filter_t* filter, const char* lo, size_t lo_length, const char* hi, size_t hi_length);

size_t bloomrf_memory_bytes(const bloomrf_filter_t* filter);

#ifdef __cplusplus
}
#endif