//
// Created by crizz on 21.10.26.
//
/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <iosfwd>
#include <string>
#include <open_bloomrf/storage/storage_layout.hpp>
#include <open_bloomrf/storage/serializable.hpp>

namespace open_bloomrf {

    /// A single trace tree covering a fixed-width slice of the key space.
    class TraceLevel {
    public:
        TraceLevel(std::uint8_t height,
                  std::uint8_t hash_functions,
                  std::uint8_t base_level = 0,
                  StorageAreaType area = StorageAreaType::None);

        /**
         * Width of a trace.
         * @return Trace-width in bits.
         */
        [[nodiscard]] constexpr std::uint16_t width() const noexcept {
            return static_cast<uint16_t>(1U << (this->height_ - 1));
        }

        /**
         * Number of levels covered by the trace in an implicit dyadic trace tree.
         * @return Number of levels (height)
         */
        [[nodiscard]] constexpr std::uint8_t levels_in_tree() const noexcept {
            return static_cast<uint8_t>(this->height_ - 1);
        }

        /**
         * Number of levels handled by the trace in an implicit dyadic trace tree.
         * This is typically the height (number of levels) of the trace tree + 1 extra level encoded in the hash.
         * @return Number of levels handled
         */
        [[nodiscard]] constexpr std::uint8_t levels_handled() const noexcept {
            return height_;
        }

        /**
         * Number of hash functions in the layer. For replicating hash functions this value is > 1.
         * @return Number of hash functions
         */
        [[nodiscard]] constexpr std::uint8_t hash_functions() const noexcept {
            return hash_functions_;
        }

        /**
         * TraceLevels are layers of a DyadicTraceTree. The level of the layer depends on the base level.
         * @return Base level of TraceTree
         */
        [[nodiscard]] constexpr std::uint8_t base_level() const noexcept {
            return base_level_;
        }

        /**
         * A small number, which helps to get the subkey for trace calculations
         * Example: For char (8 Bits), we can handle 8 subkeys (0-7), so the subkey can be extracted with an AND with 7.
         * @return Subkey-helper bitmask
         */
        [[nodiscard]] constexpr std::uint16_t subkey_helper() const noexcept {
            return static_cast<uint16_t>(this->width() - 1U);
        }

        /**
         * Exact storage area guarantees no false-positives for its layer, however, with pow2 space requirements.
         * @return Is exact layer.
         */
        [[nodiscard]] constexpr bool is_exact() const noexcept {
            return this->area() == StorageAreaType::Exact;
        }

        /**
         * Storage area meta-data. Defines the begin, end and size of a storage area. Required for offset and modulo.
         * @return Storage area
         */
        [[nodiscard]] constexpr StorageAreaType area() const noexcept {
            return area_;
        }

        [[nodiscard]] std::string to_string() const;

        friend std::ostream& operator<<(std::ostream& os, const TraceLevel& tree) {
            return os << tree.to_string();
        }

        [[nodiscard]] std::vector<std::uint8_t> serialize() const {
            return {
                height_,
                hash_functions_,
                base_level_,
                static_cast<std::uint8_t>(area_)
            };
        }

        [[nodiscard]] static TraceLevel deserialize(std::span<const std::uint8_t> buf) {
            if (buf.size() < 4) {
                throw std::invalid_argument("TraceLevel buffer too small (expected 4 bytes).");
            }
            return {
                buf[0],
                buf[1],
                buf[2],
                static_cast<StorageAreaType>(buf[3])};
        }

    private:
        std::uint8_t height_;
        std::uint8_t hash_functions_;
        std::uint8_t base_level_;
        StorageAreaType area_;


    };
    static_assert(Serializable<TraceLevel>);
}
