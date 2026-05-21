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

// zkVM shadow of category/execution/ethereum/state2/state_deltas.hpp.
// The host backs StorageDeltas / StateDeltas / Code with
// oneapi::tbb::concurrent_hash_map; TBB doesn't compile on RISC-V (its
// _export.h hits `#error "Unknown platform/compiler"`), and the zkVM is
// single-threaded anyway. Swap in ankerl::unordered_dense::segmented_map
// — same type names, no concurrent semantics needed.
//
// The host's binary-layout static_asserts are dropped (ankerl has a
// different footprint). Phase 4 (BlockState::merge under
// execute_block_zkvm) will need an accessor-shaped wrapper around find();
// not required for Phase 2/3, which never instantiates these maps.

#pragma once

#include <category/core/config.hpp>

#include <category/core/address.hpp>
#include <category/core/byte_string.hpp>
#include <category/core/bytes.hpp>
#include <category/execution/ethereum/core/account.hpp>
#include <category/vm/code.hpp>

#include <ankerl/unordered_dense.h>

#include <optional>
#include <utility>

MONAD_NAMESPACE_BEGIN

template <class T>
using Delta = std::pair<T const, T>;

using AccountDelta = Delta<std::optional<Account>>;
using StorageDelta = Delta<bytes32_t>;

using StorageDeltas =
    ankerl::unordered_dense::segmented_map<bytes32_t, StorageDelta>;

struct StateDelta
{
    AccountDelta account;
    StorageDeltas storage{};
};

using StateDeltas =
    ankerl::unordered_dense::segmented_map<Address, StateDelta>;

using Code =
    ankerl::unordered_dense::segmented_map<bytes32_t, vm::SharedIntercode>;

MONAD_NAMESPACE_END
