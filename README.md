# open_bloomrf

**open_bloomrf** is a work-in-progress C++ library rewrite for fast point &
range queries over hierarchical, dyadic data structures based on 
[**bloomRF: On Performing Range-Queries in Bloom-Filters with 
Piecewise-Monotone Hash Functions and Prefix Hashing**](
https://openproceedings.org/2023/conf/edbt/paper-190.pdf)
(EDBT Best Paper Award 2023).

The project explores a storage design that combines:

- Point and range probe support in bloom filters
- An implicit dyadic trace tree for hierarchical range pruning
- Trace-level-aware accessors
- Cache-line-sized bitmap blocks for compact hierarchical membership state
- SIMD-friendly block operations
- Online-support by supporting atomic insertions
- Independent C++23 configuration planner and analytical FPR estimator for open_bloomrf (Does not use advisor heuristics from the original bloomRF paper)


## Motivation

The goal is to support efficient range queries where a query does not need to
inspect every element. Instead, the system progressively narrows a set of
candidate ranges while descending through a dyadic tree.

At each level, only traces that may still contain a matching value remain in
the candidate set. Storage is organized so that these checks can be performed
using compact bit operations rather than per-element comparisons.

## Build

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

## Roadmap

- [x] Cache-line bitmap blocks
- [x] Word- and block-level OR and mask operations
- [x] Implicit dyadic trace scheme
- [x] Storage and trace-tree tests
- [x] Trace accessor layer
- [x] Range-query pruning
- [x] Advanced Dyadic Trace Tree Configurations
- [x] Common filter interface
- [x] Benchmarks
- [x] Serialization support
- [ ] Advanced Correlated / Skewed Data Handling
- [ ] CLI Tool & Filter Stream Service Integration

## Quick Start

### Numeric & String Filter (C++23)
```cpp
#include "open_bloomrf/open_bloomrf.hpp"

// Numeric range filter
auto filter = open_bloomrf::NumericBloomRF::create({
    .expected_elements = 1'000'000,
    .bits_per_key = 12.0,
    .expected_range_length = 256
});
filter.insert(42ULL);
bool has_range = filter.contains_range(40ULL, 50ULL);

// Case-insensitive string range filter
auto str_filter = open_bloomrf::StringBloomRF::create({
    .expected_elements = 100'000,
    .bits_per_key = 14.0,
    .expected_range_length = 16
});
str_filter.insert(std::string_view{"Order_2026_001"});
bool str_hit = str_filter.contains_range(
    std::string_view{"order_2026_000"},
    std::string_view{"order_2026_099"});

// Persistence & Zero-Copy mmap
const std::vector<std::uint8_t> bytes = filter.serialize();
auto restored = open_bloomrf::NumericBloomRF::deserialize(bytes);
auto mapped   = open_bloomrf::NumericBloomRF::from_mmap(aligned_mmap_span);
```


## License

Copyright (c) 2026 cR!zZ.  
All rights reserved.

This project is not licensed for redistribution or commercial use.