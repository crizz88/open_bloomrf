//
// Created by crizz on 15.12.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */


#include "open_bloomrf/storage/bit_array.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace open_bloomrf {
    namespace {

    TEST(BitArraySerializationTest, SerializeDeserializeAndFromMmapWork) {
        // 1. Create BitArray and set bits across multiple blocks
        BitArray original(4);
        ASSERT_FALSE(original.is_read_only());
        original.block(0).or_word(0, 0xDEADBEEFCAFEBABEULL);
        original.block(2 * CachelineBlock::kBytes).or_word(7, 0x123456789ABCDEF0ULL);

        EXPECT_TRUE(original.block(0).any_word(0, 0xDEADBEEFCAFEBABEULL));
        EXPECT_TRUE(original.block(2 * CachelineBlock::kBytes).any_word(7, 0x123456789ABCDEF0ULL));
        EXPECT_FALSE(original.block(CachelineBlock::kBytes).any_word(0, ~std::uint64_t{0}));

        // 2. Serialize to binary buffer
        const std::vector<std::uint8_t> bytes = original.serialize();
        EXPECT_EQ(bytes.size(), 4 * CachelineBlock::kBytes);

        // 3. Deserialize (copying into an owning, writable BitArray)
        BitArray restored = BitArray::deserialize(bytes);
        EXPECT_FALSE(restored.is_read_only());
        EXPECT_EQ(restored.block_count(), 4U);
        EXPECT_TRUE(restored.block(0).any_word(0, 0xDEADBEEFCAFEBABEULL));
        EXPECT_TRUE(restored.block(2 * CachelineBlock::kBytes).any_word(7, 0x123456789ABCDEF0ULL));

        // Must remain writable after deserialize
        restored.block(CachelineBlock::kBytes).or_word(1, 0x42ULL);
        EXPECT_TRUE(restored.block(CachelineBlock::kBytes).any_word(1, 0x42ULL));

        // 4. Zero-copy from_mmap using a guaranteed 64-byte aligned buffer
        alignas(CachelineBlock::kBytes) std::array<std::uint8_t, 4 * CachelineBlock::kBytes> aligned_buf{};
        std::memcpy(aligned_buf.data(), bytes.data(), bytes.size());

        const auto& mapped = BitArray::from_mmap(aligned_buf);
        EXPECT_TRUE(mapped.is_read_only());
        EXPECT_EQ(mapped.block_count(), 4U);
        EXPECT_TRUE(mapped.block(0).any_word(0, 0xDEADBEEFCAFEBABEULL));
        EXPECT_TRUE(mapped.block(2 * CachelineBlock::kBytes).any_word(7, 0x123456789ABCDEF0ULL));

        // Mutating a zero-copy mapped BitArray must throw
        auto mutable_mapped = BitArray::from_mmap(aligned_buf);
        EXPECT_THROW((void)mutable_mapped.block(0).or_word(0, 1ULL), std::logic_error);

        // 5. Unaligned buffer must be rejected by from_mmap
        std::vector<std::uint8_t> unaligned_storage(4 * CachelineBlock::kBytes + 16, 0);
        std::uint8_t* ptr = unaligned_storage.data();
        if ((reinterpret_cast<std::uintptr_t>(ptr) % CachelineBlock::kBytes) == 0) {
            ++ptr;
        }
        EXPECT_THROW(
            (void)BitArray::from_mmap(std::span<const std::uint8_t>(ptr, 4 * CachelineBlock::kBytes)),
            std::invalid_argument);
    }

    }
}
