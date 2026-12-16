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

#pragma once

#include <concepts>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace open_bloomrf {

    template <typename T>
    concept Serializable = requires(const T& obj, std::span<const std::uint8_t> buf) {
        { obj.serialize() } -> std::same_as<std::vector<std::uint8_t>>;
        { T::deserialize(buf) } -> std::same_as<T>;
    };

    template <typename T>
    concept MmapDeserializable = Serializable<T> && requires(std::span<const std::uint8_t> buf) {
        { T::from_mmap(buf) } -> std::same_as<T>;
    };

}