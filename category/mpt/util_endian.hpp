// Copyright (C) 2025-26 Category Labs, Inc.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

// The byte-swap / serialize helpers from mpt/util.hpp, extracted into a
// header that doesn't pull in async/util.hpp → async/config.hpp →
// <linux/types.h>. Lets consumers like execution/ethereum/db/commit_builder.cpp
// use serialize_as_big_endian without the bare-metal zkVM cross-compile
// tripping on Linux kernel headers.

#pragma once

#include <category/core/assert.h>
#include <category/core/byte_string.hpp>
#include <category/mpt/config.hpp>
#include <category/mpt/nibbles_view.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <stdexcept>

MONAD_MPT_NAMESPACE_BEGIN

//! convert an integral's least significant N bytes to a size-N byte string
template <int N, std::unsigned_integral UnsignedInteger>
inline byte_string serialize_as_big_endian(UnsignedInteger n)
{
    MONAD_ASSERT(N <= sizeof(UnsignedInteger));

    // std::byteswap is C++23 only, using GCC intrinsic instead
    if constexpr (std::endian::native != std::endian::big) {
        if constexpr (sizeof(UnsignedInteger) <= 2) {
            n = __builtin_bswap16(n);
        }
        else if constexpr (sizeof(UnsignedInteger) == 4) {
            n = __builtin_bswap32(n);
        }
        else if constexpr (sizeof(UnsignedInteger) == 8) {
            n = __builtin_bswap64(n);
        }
        else {
            return serialize_as_big_endian<N>(static_cast<uint64_t>(n));
        }
    }
    auto arr =
        std::bit_cast<std::array<unsigned char, sizeof(UnsignedInteger)>>(n);
    return byte_string{arr.data() + sizeof(n) - N, N};
}

template <std::unsigned_integral UnsignedInteger>
inline UnsignedInteger deserialize_from_big_endian(NibblesView const in)
{
    if (in.nibble_size() > sizeof(UnsignedInteger) * 2) {
        throw std::runtime_error(
            "input bytes to deserialize must be less than or "
            "equal to sizeof output type\n");
    }
    UnsignedInteger out = 0;
    UnsignedInteger bit = static_cast<UnsignedInteger>(
        1UL << (std::max((in.nibble_size() - 1), 0) * 4));
    for (auto i = 0; i < in.nibble_size(); ++i, bit >>= 4) {
        out += static_cast<UnsignedInteger>(
            in.get(static_cast<unsigned char>(i)) * bit);
    }
    return out;
}

//! serialize a value as it is to a byte string
template <std::integral V>
inline byte_string serialize(V n)
{
    static_assert(std::endian::native == std::endian::little);
    auto arr = std::bit_cast<std::array<unsigned char, sizeof(V)>>(n);
    return byte_string{arr.data(), arr.size()};
}

MONAD_MPT_NAMESPACE_END
