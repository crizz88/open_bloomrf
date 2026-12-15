//
// Created by crizz on 26.10.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "cache_line_block.hpp"
#include "serializable.hpp"

namespace open_bloomrf {

    class BitArray {
    public:
        explicit BitArray(std::uint64_t block_count)
            : owned_blocks_(block_count)
            , view_(owned_blocks_)
        {
            if (block_count == 0) {
                throw std::invalid_argument("block count must be greater than zero");
            }
        }

        BitArray(const BitArray& other)
            : owned_blocks_(other.owned_blocks_)
            , view_(owned_blocks_.empty() ? other.view_ : std::span<const CachelineBlock>(owned_blocks_))
        {}

        BitArray(BitArray&& other) noexcept
            : owned_blocks_(std::move(other.owned_blocks_))
            , view_(owned_blocks_.empty() ? other.view_ : std::span<const CachelineBlock>(owned_blocks_))
        {}

        BitArray& operator=(const BitArray& other) {
            if (this != &other) {
                owned_blocks_ = other.owned_blocks_;
                view_ = owned_blocks_.empty() ? other.view_ : std::span<const CachelineBlock>(owned_blocks_);
            }
            return *this;
        }

        BitArray& operator=(BitArray&& other) noexcept {
            if (this != &other) {
                owned_blocks_ = std::move(other.owned_blocks_);
                view_ = owned_blocks_.empty() ? other.view_ : std::span<const CachelineBlock>(owned_blocks_);
            }
            return *this;
        }

        [[nodiscard]] bool is_read_only() const noexcept { return owned_blocks_.empty(); }

        [[nodiscard]] constexpr std::uint64_t block_count() const noexcept { return view_.size(); }

        [[nodiscard]] constexpr std::uint64_t size_bytes() const noexcept {
            return view_.size() * CachelineBlock::kBytes;
        }

        [[nodiscard]] CachelineBlock& block(std::uint64_t byte_offset) {
            if (owned_blocks_.empty()) {
                throw std::logic_error("Cannot mutate a zero-copy mapped BitArray.");
            }
            return owned_blocks_.at(byte_offset / CachelineBlock::kBytes);
        }

        [[nodiscard]] const CachelineBlock& block(std::uint64_t byte_offset) const {
            const auto idx = byte_offset / CachelineBlock::kBytes;
            if (idx >= view_.size()) {
                throw std::out_of_range("BitArray byte_offset out of range.");
            }
            return view_[idx];
        }

        // --- Serializable / MmapDeserializable ---

        [[nodiscard]] std::vector<std::uint8_t> serialize() const {
            std::vector<std::uint8_t> out(size_bytes());
            std::memcpy(out.data(), view_.data(), out.size());
            return out;
        }

        [[nodiscard]] static BitArray deserialize(std::span<const std::uint8_t> buf) {
            if (buf.empty() || (buf.size() % CachelineBlock::kBytes) != 0) {
                throw std::invalid_argument("Invalid BitArray buffer size (must be non-zero multiple of 64 bytes).");
            }
            BitArray arr(buf.size() / CachelineBlock::kBytes);
            std::memcpy(arr.owned_blocks_.data(), buf.data(), buf.size());
            return arr;
        }

        [[nodiscard]] static BitArray from_mmap(std::span<const std::uint8_t> buf) {
            if (buf.empty() || (buf.size() % CachelineBlock::kBytes) != 0) {
                throw std::invalid_argument("Invalid mapped BitArray size (must be non-zero multiple of 64 bytes).");
            }
            if ((std::bit_cast<std::uintptr_t>(buf.data()) % CachelineBlock::kBytes) != 0) {
                throw std::invalid_argument("Mapped BitArray buffer is not 64-byte aligned.");
            }
            BitArray arr;
            arr.view_ = std::span<const CachelineBlock>(
                reinterpret_cast<const CachelineBlock*>(buf.data()),
                buf.size() / CachelineBlock::kBytes);
            return arr;
        }

    private:
        BitArray() = default;

        std::vector<CachelineBlock> owned_blocks_;
        std::span<const CachelineBlock> view_;
    };

    static_assert(MmapDeserializable<BitArray>);

}
