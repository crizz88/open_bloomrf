/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <numeric>
#include <vector>
#include <iostream>

#include "open_bloomrf/storage/serializable.hpp"
#include "open_bloomrf/storage/storage_layout.hpp"
#include "trace_level.hpp"

namespace open_bloomrf {

    class DyadicTraceTree {
    public:
        DyadicTraceTree(
            std::span<const TraceLevel> levels,
            const StorageLayout layout)
            : top_level_{compute_top_level(levels)},
              layers_{levels.begin(), levels.end()},
              layout_{layout} {
            if (layers_.empty()) {
                throw std::invalid_argument("empty level");
            }
            if (layers_[0].is_exact()) {
                const std::uint8_t prefix_bits = 64 - layers_[0].base_level();
                const std::size_t available_bits = region_for(0).byte_length() * 8;

                if ((std::size_t{1} << prefix_bits) != available_bits) {
                    std::cout << "Exact Layer is overlapped or wasted." << std::endl;
                }
            }
        }

        [[nodiscard]] constexpr std::uint8_t top_level() const noexcept {
            return top_level_;
        }

        [[nodiscard]] std::span<const TraceLevel> levels() const noexcept {
            return layers_;
        }

        [[nodiscard]] const TraceLevel& level(std::size_t index) const {
            return layers_.at(index);
        }

        /// Resolve the concrete byte region for a trace level.
        [[nodiscard]] StorageRegion region_for(std::size_t layer_index) const {
            const auto& level = layers_.at(layer_index);
            return layout_.region_for(level.area());
        }

        [[nodiscard]] std::vector<std::uint8_t> serialize() const {
            const auto layout_bytes = layout_.serialize(); // 25 Bytes
            const auto count = static_cast<std::uint32_t>(layers_.size());

            std::vector<std::uint8_t> out;
            out.reserve(4 + layout_bytes.size() + layers_.size() * 4);

            const auto* count_ptr = reinterpret_cast<const std::uint8_t*>(&count);
            out.insert(out.end(), count_ptr, count_ptr + sizeof(count));
            out.insert(out.end(), layout_bytes.begin(), layout_bytes.end());

            for (const auto& lvl : layers_) {
                const auto lvl_bytes = lvl.serialize();
                out.insert(out.end(), lvl_bytes.begin(), lvl_bytes.end());
            }
            return out;
        }

        [[nodiscard]] static DyadicTraceTree deserialize(std::span<const std::uint8_t> buf) {
            if (buf.size() < 29) {
                throw std::invalid_argument("DyadicTraceTree buffer too small.");
            }
            std::uint32_t count = 0;
            std::memcpy(&count, buf.data(), sizeof(count));

            if (buf.size() < 29 + static_cast<std::size_t>(count) * 4) {
                throw std::invalid_argument("Truncated DyadicTraceTree level list.");
            }

            auto layout = StorageLayout::deserialize(buf.subspan(4, 25));
            std::vector<TraceLevel> levels;
            levels.reserve(count);

            std::size_t pos = 29;
            for (std::uint32_t i = 0; i < count; ++i) {
                levels.push_back(TraceLevel::deserialize(buf.subspan(pos, 4)));
                pos += 4;
            }
            return {std::move(levels), layout};
        }

    private:
        std::uint8_t top_level_;
        std::vector<TraceLevel> layers_;
        StorageLayout const layout_;

        [[nodiscard]] static std::uint8_t compute_top_level(const std::span<const TraceLevel> levels) {
            const auto total = std::accumulate(levels.begin(),
                levels.end(), std::uint32_t{0},
                [](auto accumulator, auto level) {
                    return accumulator + level.levels_handled();
                });
            if (total > std::numeric_limits<std::uint8_t>::max()) {
                throw std::invalid_argument("trace levels exceed supported dyadic level range");
            }
            return static_cast<std::uint8_t>(total);
        }


    };

    static_assert(Serializable<DyadicTraceTree>);

}
