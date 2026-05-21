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

// Phase 2/3 — ingest a reth-format execution witness from the eth-act
// standard input interface, reconstruct the partial state trie, and emit
// its computed pre-state root as the 32-byte output. Block execution
// lands in Phase 4; for now we just verify trie reconstruction.
//
// The Rust ZisK / SP1 guest crates link this library and call
// monad_zkvm_execute_witness from their respective entrypoint!s. The C++
// side owns input/output via the eth-act standard interface
// (zkvm/core/zkvm_io.h):
//   - read_input(...)  — fetches the RLP-encoded witness buffer
//   - write_output(...) — emits the computed post-state root as 32 bytes
// Both symbols are resolved by the backend's runtime (ziskos on ZisK; the
// SP1 program crate provides a thin shim that wraps sp1_zkvm::io; the x86
// test runner provides them against a --input file).

#include <zkvm/core/zkvm_io.h>

#include <category/core/assert.h>
#include <category/core/byte_string.hpp>
#include <category/core/bytes.hpp>
#include <category/execution/ethereum/db/partial_trie_db.hpp>
#include <category/execution/ethereum/rlp/execution_witness.hpp>

#include <cstddef>
#include <cstdint>

extern "C" void monad_zkvm_execute_witness(void)
{
    std::uint8_t const *input = nullptr;
    std::size_t input_len = 0;
    read_input(&input, &input_len);

    auto witness = monad::parse_execution_witness(
        monad::byte_string_view{input, input_len});
    MONAD_ASSERT(witness.has_value());

    auto db = monad::PartialTrieDb::from_witness(
        witness.value().pre_state_root,
        witness.value().encoded_nodes,
        witness.value().encoded_codes);
    MONAD_ASSERT(db.has_value());

    monad::bytes32_t const state_root = db.value().state_root();
    write_output(state_root.bytes, sizeof(state_root.bytes));
}
