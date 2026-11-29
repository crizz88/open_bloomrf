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

#include <cstdint>
#include <iosfwd>
#include <string>
#include <open_bloomrf/storage/storage_layout.hpp>

namespace bloomrf {

    /// A single trace tree covering a fixed-width slice of the key space.
    class TraceLevel {
    public:
        TraceLevel(std::uint8_t height,
                  std::uint8_t hash_functions,
                  StorageAreaType area = StorageAreaType::None);

        /**
         * Width of a trace.
         * @return Trace-width in bits.
         */
        [[nodiscard]] constexpr std::uint16_t width() const noexcept {
            return width_;
        }

        /**
         * Number of levels covered by the trace in an implicit dyadic trace tree.
         * @return Number of levels (height)
         */
        [[nodiscard]] constexpr std::uint8_t levels_in_tree() const noexcept {
            return levels_in_tree_;
        }

        /**
         * Number of levels handled by the trace in an implicit dyadic trace tree.
         * This is typically the height (number of levels) of the trace tree + 1 extra level encoded in the hash.
         * @return Number of levels handled
         */
        [[nodiscard]] constexpr std::uint8_t levels_handled() const noexcept {
            return n_levels_handled_;
        }

        /**
         * Number of hash functions in the layer. For replicating hash functions this value is > 1.
         * @return Number of hash functions
         */
        [[nodiscard]] constexpr std::uint8_t hash_functions() const noexcept {
            return hash_functions_;
        }

        /**
         * Result of hash functions is based on byte width (8-bit). Word-offsets require recalculation for
         * different trace widths.
         * @return Location mapper shifts
         */
        [[nodiscard]] constexpr std::uint8_t location_mapper() const noexcept {
            return location_mapper_;
        }

        /**
         * A small number, which helps to get the subkey for trace calculations
         * Example: For char (8 Bits), we can handle 8 subkeys (0-7), so the subkey can be extracted with an AND with 7.
         * @return Subkey-helper bitmask
         */
        [[nodiscard]] constexpr std::uint16_t subkey_helper() const noexcept {
            return subkey_helper_;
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

    private:
        const std::uint16_t width_;
        const std::uint16_t subkey_helper_;
        const std::uint8_t levels_in_tree_;
        const std::uint8_t n_levels_handled_;
        const std::uint8_t hash_functions_;
        const std::uint8_t location_mapper_;
        const StorageAreaType area_;


        static constexpr std:: uint16_t compute_width(std::uint8_t height) noexcept {
            return static_cast<uint16_t>(1 << (height - 1));
        }
        static constexpr std::uint8_t compute_levels(std::uint8_t height) noexcept {
            return static_cast<uint8_t>(height - 1);
        }
        [[nodiscard]] constexpr std::uint16_t compute_subkey_helper() const noexcept;
        [[nodiscard]] constexpr std::uint8_t compute_location_mapper() const noexcept;

    };
}
