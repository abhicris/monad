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

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "rust/cxx.h"

#include <category/execution/monad/staking/read_valset.hpp>
#include <category/mpt/db.hpp>
#include <category/mpt/node_cursor.hpp>

namespace monad::rust
{
    struct Context;

    struct TriedbRoInner
    {
        monad::mpt::AsyncIOContext io_ctx;
        monad::mpt::Db db;
        monad::mpt::AsyncContext async_ctx;

        explicit TriedbRoInner(
            std::vector<std::filesystem::path> dbname_paths,
            uint64_t const node_lru_max_mem,
            bool const disable_mismatching_storage_pool_check)
            : io_ctx(monad::mpt::ReadOnlyOnDiskDbConfig{
                  .disable_mismatching_storage_pool_check =
                      disable_mismatching_storage_pool_check,
                  .dbname_paths = std::move(dbname_paths)})
            , db(io_ctx)
            , async_ctx(db, node_lru_max_mem)
        {
        }
    };

    std::unique_ptr<TriedbRoInner> triedb_open(
        ::rust::Str dbdirpath, uint64_t node_lru_max_mem,
        bool disable_mismatching_storage_pool_check);

    size_t
    triedb_poll(TriedbRoInner &inner, bool const blocking, size_t const count);

    uint64_t triedb_latest_proposed_version(TriedbRoInner const &inner);
    uint64_t triedb_latest_voted_version(TriedbRoInner const &inner);
    uint64_t triedb_latest_finalized_version(TriedbRoInner const &inner);
    uint64_t triedb_latest_verified_version(TriedbRoInner const &inner);
    uint64_t triedb_earliest_version(TriedbRoInner const &inner);
    uint64_t triedb_latest_version(TriedbRoInner const &inner);

    monad::bytes32_t
    triedb_latest_proposed_block_id(TriedbRoInner const &inner);
    monad::bytes32_t triedb_latest_voted_block_id(TriedbRoInner const &inner);

    ::rust::Slice<uint8_t const>
    node_cursor_value(monad::mpt::NodeCursor const &cursor);

    std::unique_ptr<monad::mpt::NodeCursor> triedb_read(
        TriedbRoInner const &inner, ::rust::Slice<uint8_t const> const key,
        uint8_t const key_len_nibbles, uint64_t const block_id);

    void triedb_async_read(
        TriedbRoInner &inner, ::rust::Slice<uint8_t const> key,
        uint8_t key_len_nibbles, uint64_t block_id, Context *ctx);

    bool triedb_traverse(
        TriedbRoInner &inner, ::rust::Slice<uint8_t const> key,
        uint8_t key_len_nibbles, uint64_t block_id, Context *ctx);

    void triedb_async_ranged_get(
        TriedbRoInner &inner, ::rust::Slice<uint8_t const> prefix_key,
        uint8_t prefix_key_len_nibbles, ::rust::Slice<uint8_t const> min_key,
        uint8_t min_key_len_nibbles, ::rust::Slice<uint8_t const> max_key,
        uint8_t max_key_len_nibbles, uint64_t block_id, Context *ctx);

    void triedb_async_traverse(
        TriedbRoInner &inner, ::rust::Slice<uint8_t const> key,
        uint8_t key_len_nibbles, uint64_t block_id, Context *ctx);

    std::unique_ptr<std::vector<monad::staking::Validator>> triedb_read_valset(
        TriedbRoInner &inner, size_t block_num, uint64_t requested_epoch);
} // namespace monad::rust
