//
// Created by crizz on 17.11.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <variant>

namespace open_bloomrf {
    template <class... Ts>
    struct overloaded : Ts... {
        using Ts::operator()...;
    };

    class TraceMask {
    public:
        using Word64  = std::uint64_t;
        using Word512 = std::array<std::uint64_t, 8>;

        TraceMask() noexcept = default;

        constexpr TraceMask(Word64 word) noexcept
            : data_{word}
        {}

        constexpr TraceMask(const Word512& words) noexcept
            : data_{words}
        {}


        [[nodiscard]] constexpr std::span<const std::uint64_t> words() const noexcept {
            if (const auto* w64 = std::get_if<Word64>(&data_)) {
                return {w64, 1};
            }
            return std::get<Word512>(data_);
        }

        [[nodiscard]] constexpr std::uint64_t word(std::size_t idx = 0) const noexcept {
            if (const auto* w64 = std::get_if<Word64>(&data_)) {
                assert(idx == 0);
                return *w64;
            }
            return std::get<Word512>(data_)[idx];
        }

        [[nodiscard]] constexpr std::size_t word_count() const noexcept {
            return this->words().size();
        }


        constexpr TraceMask& operator&=(const TraceMask& rhs) noexcept {
            assert(word_count() == rhs.word_count());
            if (word_count() == 1) {
                std::get<Word64>(data_) &= std::get<Word64>(rhs.data_);
            } else {
                auto& lhs_w = std::get<Word512>(data_);
                const auto& rhs_w = std::get<Word512>(rhs.data_);
                for (std::size_t i = 0; i < 8; ++i) {
                    lhs_w[i] &= rhs_w[i];
                }
            }
            return *this;
        }

        [[nodiscard]] std::size_t popcount() const noexcept {
            if (word_count() == 1) {
                return static_cast<std::size_t>(std::popcount(std::get<Word64>(data_)));
            }
            std::size_t sum = 0;
#pragma omp simd reduction(+:sum)
            for (std::uint64_t w : std::get<Word512>(data_)) {
                sum += static_cast<std::size_t>(std::popcount(w));
            }
            return sum;
        }



        template <typename Visitor>
        constexpr decltype(auto) visit(Visitor&& vis) const noexcept {
            return std::visit(std::forward<Visitor>(vis), data_);
        }

    private:
        std::variant<Word64, Word512> data_;
    };


} // namespace bloomrf