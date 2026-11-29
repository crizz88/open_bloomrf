//
// Created by crizz on 16.11.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <stdfloat>
#include <open_bloomrf/dyadic/dyadic_trace_tree.hpp>
#include <open_bloomrf/storage/bit_array.hpp>

#include "trace_mask.hpp"

namespace bloomrf {
    class EncodedKey;


    class TraceAccessor {
    public:
        TraceAccessor(DyadicTraceTree const & trace_tree,
            BitArray const & bit_array,
            std::uint8_t const layer_index) noexcept
        : trace_tree_{trace_tree}
        , bit_array_{bit_array}
        , layer_index_{layer_index}
        {
            const auto region = trace_tree_.region_for(layer_index);
            auto& first_block = bit_array_.block(region.byte_offset());
            auto size = region.byte_length() / trace_tree_.level(layer_index).width();
            //first_block[hash%size];
        }
        void set(EncodedKey key);
        [[nodiscard]] TraceMask probe(EncodedKey key) const;
        [[nodiscard]] TraceMask probe(EncodedKey lkey, EncodedKey rkey) const;
        [[nodiscard]] TraceMask probe(EncodedKey key, uint64_t hash) const;
        [[nodiscard]] TraceMask probe(EncodedKey lkey, EncodedKey rkey, uint64_t lhash, uint64_t rhash) const;
    private:
        DyadicTraceTree const & trace_tree_;
        BitArray const & bit_array_;
        std::uint8_t const layer_index_;

         // [[nodiscard]] TraceAccess access(
         //     std::size_t level_index,
         //     EncodedKey key) const;
    };

} // namespace bloomrf