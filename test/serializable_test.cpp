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
#include <cstring>
#include <stdexcept>
#include <vector>

#include <filesystem>
#include <fstream>

#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "open_bloomrf/open_bloomrf.h"
#include "open_bloomrf/open_bloomrf.hpp"
#include "open_bloomrf/dyadic/dyadic_trace_tree.hpp"
#include "open_bloomrf/dyadic/trace_level.hpp"

namespace open_bloomrf {
    namespace {

    TEST(SerializationTest, SerializeDeserializeAndFromMmapWork) {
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

    TEST(SerializationTest, TraceLevelRoundtrip) {
        const TraceLevel original(4, 2, 16, StorageAreaType::Mid);
        const auto bytes = original.serialize();
        ASSERT_EQ(bytes.size(), 4U);

        const auto restored = TraceLevel::deserialize(bytes);
        EXPECT_EQ(restored.levels_handled(), 4U);
        EXPECT_EQ(restored.hash_functions(), 2U);
        EXPECT_EQ(restored.base_level(), 16U);
        EXPECT_EQ(restored.area(), StorageAreaType::Mid);

        EXPECT_THROW((void)TraceLevel::deserialize(std::span<const std::uint8_t>(bytes).first(3)), std::invalid_argument);
    }

    TEST(SerializationTest, StorageLayoutRoundtrip) {
        const auto seg = StorageLayout::segmented(4096, 1024, 2048);
        const auto seg_bytes = seg.serialize();
        ASSERT_EQ(seg_bytes.size(), 25U);

        const auto restored_seg = StorageLayout::deserialize(seg_bytes);
        EXPECT_TRUE(restored_seg.is_segmented());
        EXPECT_EQ(restored_seg.filter_size_bytes(), 4096U);
        EXPECT_EQ(restored_seg.region_for(StorageAreaType::Exact).byte_length(), 1024U);
        EXPECT_EQ(restored_seg.region_for(StorageAreaType::Mid).byte_length(), 2048U);
        EXPECT_EQ(restored_seg.region_for(StorageAreaType::Tail).byte_length(), 1024U);

        const auto flat = StorageLayout::flat(2048);
        const auto restored_flat = StorageLayout::deserialize(flat.serialize());
        EXPECT_FALSE(restored_flat.is_segmented());
        EXPECT_EQ(restored_flat.filter_size_bytes(), 2048U);
    }

    TEST(SerializationTest, DyadicTraceTreeRoundtrip) {
        const auto layout = StorageLayout::segmented(4096, 1024, 1024);
        const std::vector<TraceLevel> levels{
            TraceLevel(10, 1, 51, StorageAreaType::Exact),
            TraceLevel(4,  2, 50, StorageAreaType::Mid),
            TraceLevel(8,  1, 42, StorageAreaType::Tail)
        };
        const DyadicTraceTree original(levels, layout);

        const auto bytes = original.serialize();
        const auto restored = DyadicTraceTree::deserialize(bytes);

        ASSERT_EQ(restored.levels().size(), 3U);
        EXPECT_EQ(restored.levels()[0].base_level(), 51U);
        EXPECT_EQ(restored.levels()[1].hash_functions(), 2U);
        EXPECT_EQ(restored.levels()[2].area(), StorageAreaType::Tail);
        EXPECT_EQ(restored.region_for(1).byte_offset(), 1024U);
        EXPECT_EQ(restored.region_for(2).byte_length(), 2048U);
    }

    TEST(BloomRFSerializationTest, NumericContainerAndZeroCopyMmapRoundtrip) {
        auto original = NumericBloomRF::create({
            .expected_elements = 2'000,
            .bits_per_key = 12.0,
            .expected_range_length = 32
        });
        original.insert(100ULL);
        original.insert(200ULL);
        original.insert(5'000ULL);

        // 1. All-in-One Container: serialize() -> deserialize() (modifiable!)
        const std::vector<std::uint8_t> container = original.serialize();
        auto restored = NumericBloomRF::deserialize(container);
        EXPECT_TRUE(restored.contains(100ULL));
        EXPECT_TRUE(restored.contains(200ULL));
        EXPECT_TRUE(restored.contains_range(4'990ULL, 5'010ULL));
        EXPECT_FALSE(restored.contains_range(10'000ULL, 10'500ULL));

        // still modifiable
        restored.insert(9'999ULL);
        EXPECT_TRUE(restored.contains(9'999ULL));

        // 2. Zero-Copy from_mmap()
        alignas(CachelineBlock::kBytes) std::vector<std::uint8_t> aligned_storage(container.size() + 64);
        auto* aligned_ptr = reinterpret_cast<std::uint8_t*>(
            (reinterpret_cast<std::uintptr_t>(aligned_storage.data()) + 63) & ~std::uintptr_t{63});
        std::memcpy(aligned_ptr, container.data(), container.size());

        const auto mapped = NumericBloomRF::from_mmap(std::span<const std::uint8_t>(aligned_ptr, container.size()));
        EXPECT_TRUE(mapped.contains(100ULL));
        EXPECT_TRUE(mapped.contains_range(190ULL, 210ULL));
        EXPECT_FALSE(mapped.contains_range(20'000ULL, 20'500ULL));
    }

    TEST(BloomRFSerializationTest, ServiceMetadataSplitAndStringCAbiRoundtrip) {
        auto str_filter = StringBloomRF::create({
            .expected_elements = 1'000,
            .bits_per_key = 12.0,
            .expected_range_length = 16
        });
        str_filter.insert(std::string_view{"Order_2026_001"});
        str_filter.insert(std::string_view{"Order_2026_099"});

        const auto meta_bytes = str_filter.serialize_metadata();
        const auto bit_bytes  = str_filter.storage().serialize();

        alignas(CachelineBlock::kBytes) std::array<std::uint8_t, 65536> mmap_arena{};
        ASSERT_LE(bit_bytes.size(), mmap_arena.size());
        std::memcpy(mmap_arena.data(), bit_bytes.data(), bit_bytes.size());

        const auto service_filter = StringBloomRF::from_metadata_and_mmap(
            meta_bytes,
            std::span<const std::uint8_t>(mmap_arena.data(), bit_bytes.size()));

        EXPECT_TRUE(service_filter.contains(std::string_view{"order_2026_001"}));
        EXPECT_TRUE(service_filter.contains_range(std::string_view{"order_2026_000"}, std::string_view{"order_2026_050"}));
        EXPECT_FALSE(service_filter.contains_range(std::string_view{"zzzz_000"}, std::string_view{"zzzz_999"}));

        const bloomrf_config_t cfg{
            .expected_elements = 1'000,
            .bits_per_key = 12.0,
            .expected_range_length = 16,
            .correlated = false
        };
        open_bloomrf_filter_t* c_orig = bloomrf_create_string(&cfg);
        bloomrf_insert_str(c_orig, "invoice_42", 10);

        const std::size_t needed = bloomrf_serialize(c_orig, nullptr, 0);
        ASSERT_GT(needed, 0U);
        std::vector<std::uint8_t> c_buf(needed);
        ASSERT_EQ(bloomrf_serialize(c_orig, c_buf.data(), c_buf.size()), needed);

        open_bloomrf_filter_t* c_restored = bloomrf_deserialize(c_buf.data(), c_buf.size(), true);
        ASSERT_NE(c_restored, nullptr);
        EXPECT_TRUE(bloomrf_contains_str(c_restored, "INVOICE_42", 10));
        EXPECT_FALSE(bloomrf_contains_str(c_restored, "invoice_99", 10));

        bloomrf_destroy(c_orig);
        bloomrf_destroy(c_restored);
    }

    TEST(BloomRFSerializationTest, DiskPersistenceAndRealFileMmapRoundtrip) {
        namespace fs = std::filesystem;
        const fs::path temp_file = fs::temp_directory_path() / "open_bloomrf_roundtrip_test.obrf";

        // clean-up
        std::error_code ec;
        fs::remove(temp_file, ec);

        // 1. create persistent filter
        {
            auto filter = NumericBloomRF::create({
                .expected_elements = 5'000,
                .bits_per_key = 12.0,
                .expected_range_length = 64
            });
            filter.insert(42ULL);
            filter.insert(1337ULL);
            filter.insert(900'000ULL);

            const auto bytes = filter.serialize();
            std::ofstream out(temp_file, std::ios::binary);
            ASSERT_TRUE(out.is_open());
            out.write(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
            ASSERT_TRUE(out.good());
        }

        // 2. read & probe
        {
            std::ifstream in(temp_file, std::ios::binary | std::ios::ate);
            ASSERT_TRUE(in.is_open());
            const auto file_size = static_cast<std::size_t>(in.tellg());
            in.seekg(0);

            std::vector<std::uint8_t> buf(file_size);
            in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(file_size));
            ASSERT_TRUE(in.good());

            auto restored = NumericBloomRF::deserialize(buf);
            EXPECT_TRUE(restored.contains(42ULL));
            EXPECT_TRUE(restored.contains(1337ULL));
            EXPECT_TRUE(restored.contains_range(899'990ULL, 900'010ULL));
            EXPECT_FALSE(restored.contains_range(500'000ULL, 500'100ULL));
        }

#if defined(__unix__) || defined(__APPLE__)
        // 3. mmap
        {
            const int fd = ::open(temp_file.c_str(), O_RDONLY);
            ASSERT_GE(fd, 0);

            struct stat st{};
            ASSERT_EQ(::fstat(fd, &st), 0);
            const auto mapped_size = static_cast<std::size_t>(st.st_size);

            void* addr = ::mmap(nullptr, mapped_size, PROT_READ, MAP_PRIVATE, fd, 0);
            ASSERT_NE(addr, MAP_FAILED);

            const auto mapped_filter = NumericBloomRF::from_mmap(
                std::span<const std::uint8_t>(static_cast<const std::uint8_t*>(addr), mapped_size));

            EXPECT_TRUE(mapped_filter.contains(42ULL));
            EXPECT_TRUE(mapped_filter.contains(1337ULL));
            EXPECT_TRUE(mapped_filter.contains_range(899'990ULL, 900'010ULL));
            EXPECT_FALSE(mapped_filter.contains_range(500'000ULL, 500'100ULL));

            ::munmap(addr, mapped_size);
            ::close(fd);
        }
#endif

        fs::remove(temp_file, ec);
    }

    }
}
