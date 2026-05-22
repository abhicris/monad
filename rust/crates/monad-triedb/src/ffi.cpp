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

#include "monad-triedb/include/ffi.h"
#include "monad-triedb/src/ffi.rs.h"

#include <category/async/connected_operation.hpp>
#include <category/core/assert.h>
#include <category/core/byte_string.hpp>
#include <category/core/log.hpp>
#include <category/core/nibble.h>
#include <category/mpt/compute.hpp>
#include <category/mpt/db.hpp>
#include <category/mpt/nibbles_view.hpp>
#include <category/mpt/node.hpp>
#include <category/mpt/node_cursor.hpp>
#include <category/mpt/ondisk_db_config.hpp>
#include <category/mpt/traverse.hpp>
#include <category/mpt/traverse_util.hpp>

#include <cassert>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>
#include <vector>

namespace monad::rust
{
    void nibbles_to_bytes(
        uint8_t *dest, monad::mpt::NibblesView const nibbles,
        size_t const nibble_count)
    {
        for (unsigned n = 0; n < static_cast<unsigned>(nibble_count); ++n) {
            set_nibble(dest, n, nibbles.get(n));
        }
    }

    monad::mpt::NibblesView key_to_nibbles_view(
        ::rust::Slice<uint8_t const> key, uint8_t const key_len_nibbles)
    {
        return monad::mpt::NibblesView{
            0u, static_cast<unsigned>(key_len_nibbles), key.data()};
    }

    std::unique_ptr<TriedbRoInner> triedb_open(
        ::rust::Str dbdirpath, uint64_t const node_lru_max_mem,
        bool const disable_mismatching_storage_pool_check)
    {
        std::string const path{dbdirpath.data(), dbdirpath.size()};

        std::vector<std::filesystem::path> paths;
        std::error_code ec;

        if (std::filesystem::is_block_file(path, ec)) {
            paths.emplace_back(path);
        }
        else if (!ec) {
            for (auto const &file :
                 std::filesystem::directory_iterator(path, ec)) {
                paths.emplace_back(file.path());
            }
        }

        if (ec) {
            LOG_ERROR("Failed to inspect database path: {} ({})", path, ec);
            return nullptr;
        }

        try {
            return std::make_unique<TriedbRoInner>(
                std::move(paths),
                node_lru_max_mem,
                disable_mismatching_storage_pool_check);
        }
        catch (std::exception const &e) {
            LOG_ERROR("Failed to open triedb: {}", e.what());
            return nullptr;
        }
    }

    ::rust::Slice<uint8_t const>
    node_cursor_value(monad::mpt::NodeCursor const &cursor)
    {
        auto const &value = cursor.node->value();
        return {value.data(), value.size()};
    }

    size_t
    triedb_poll(TriedbRoInner &db, bool const blocking, size_t const count)
    {
        return db.db.poll(blocking, count);
    }

    uint64_t triedb_latest_proposed_version(TriedbRoInner const &db)
    {
        return db.db.get_latest_proposed_version();
    }

    uint64_t triedb_latest_voted_version(TriedbRoInner const &db)
    {
        return db.db.get_latest_voted_version();
    }

    uint64_t triedb_latest_finalized_version(TriedbRoInner const &db)
    {
        return db.db.get_latest_finalized_version();
    }

    uint64_t triedb_latest_verified_version(TriedbRoInner const &db)
    {
        return db.db.get_latest_verified_version();
    }

    uint64_t triedb_earliest_version(TriedbRoInner const &db)
    {
        return db.db.get_earliest_version();
    }

    uint64_t triedb_latest_version(TriedbRoInner const &db)
    {
        return db.db.get_latest_version();
    }

    monad::bytes32_t triedb_latest_proposed_block_id(TriedbRoInner const &db)
    {
        return db.db.get_latest_proposed_block_id();
    }

    monad::bytes32_t triedb_latest_voted_block_id(TriedbRoInner const &db)
    {
        return db.db.get_latest_voted_block_id();
    }

    std::unique_ptr<monad::mpt::NodeCursor> triedb_read(
        TriedbRoInner const &db, ::rust::Slice<uint8_t const> const key,
        uint8_t const key_len_nibbles, uint64_t const block_id)
    {
        auto result = db.db.find(
            monad::mpt::NibblesView{
                0u, static_cast<unsigned>(key_len_nibbles), key.data()},
            block_id);
        if (!result.has_value()) {
            return nullptr;
        }
        return std::make_unique<monad::mpt::NodeCursor>(
            std::move(result.value()));
    }

    struct AsyncReadReceiver
    {
        Context *ctx;

        void set_value(
            monad::async::erased_connected_operation *state,
            monad::async::result<monad::byte_string> result)
        {
            if (!result) {
                ::rust::Slice<uint8_t const> empty{};
                async_read_on_complete(ctx, empty, false);
            }
            else {
                auto const &value = result.value();
                ::rust::Slice<uint8_t const> view{value.data(), value.size()};
                async_read_on_complete(ctx, view, true);
            }
            delete state;
        }
    };

    void triedb_async_read(
        TriedbRoInner &db, ::rust::Slice<uint8_t const> const key,
        uint8_t const key_len_nibbles, uint64_t const block_id,
        Context *const ctx)
    {
        auto *state = new auto(monad::async::connect(
            monad::mpt::make_get_sender(
                &db.async_ctx,
                key_to_nibbles_view(key, key_len_nibbles),
                block_id),
            AsyncReadReceiver{ctx}));
        state->initiate();
    }

    class TraverseMachineWithCallback final : public monad::mpt::TraverseMachine
    {
    private:
        Context *ctx_;
        monad::mpt::Nibbles path_;

    public:
        TraverseMachineWithCallback(
            Context *const ctx, monad::mpt::NibblesView const initial_path)
            : ctx_(ctx)
            , path_(initial_path)
        {
        }

        virtual bool
        down(unsigned char const branch, monad::mpt::Node const &node) override
        {
            if (branch == monad::mpt::INVALID_BRANCH) {
                return true;
            }
            path_ = monad::mpt::concat(
                monad::mpt::NibblesView{path_},
                branch,
                node.path_nibble_view());

            if (node.has_value()) {
                assert((path_.nibble_size() & 1) == 0);
                size_t const path_bytes = path_.nibble_size() / 2;
                auto path_data = std::make_unique<uint8_t[]>(path_bytes);
                nibbles_to_bytes(path_data.get(), path_, path_.nibble_size());

                auto const &value = node.value();
                ::rust::Slice<uint8_t const> key_slice{
                    path_data.get(), path_bytes};
                ::rust::Slice<uint8_t const> value_slice{
                    value.data(), value.size()};
                traverse_value_callback(ctx_, key_slice, value_slice);
                return false;
            }
            return true;
        }

        virtual void
        up(unsigned char const branch, monad::mpt::Node const &node) override
        {
            monad::mpt::NibblesView const path_view{path_};
            int const rem_size = [&] {
                if (branch == monad::mpt::INVALID_BRANCH) {
                    return 0;
                }
                return path_view.nibble_size() - 1 -
                       node.path_nibble_view().nibble_size();
            }();
            path_ = path_view.substr(0, static_cast<unsigned>(rem_size));
        }

        virtual std::unique_ptr<TraverseMachine> clone() const override
        {
            return std::make_unique<TraverseMachineWithCallback>(*this);
        }
    };

    struct TraverseReceiver
    {
        Context *ctx;

        void set_value(
            monad::async::erased_connected_operation *state,
            monad::async::result<bool> res)
        {
            MONAD_ASSERT_PRINTF(
                res,
                "triedb_async_traverse: Traversing failed with %s",
                res.assume_error().message().c_str());
            traverse_finished_callback(ctx, res.assume_value());
            delete state;
        }
    };

    struct GetRootForTraverseReceiver
    {
        using ResultType =
            monad::async::result<std::shared_ptr<monad::mpt::Node>>;

        monad::mpt::detail::TraverseSender traverse_sender;
        Context *ctx;

        GetRootForTraverseReceiver(
            monad::mpt::detail::TraverseSender sender, Context *const ctx)
            : traverse_sender(std::move(sender))
            , ctx(ctx)
        {
        }

        void set_value(
            monad::async::erased_connected_operation *state, ResultType res)
        {
            if (!res) {
                traverse_finished_callback(ctx, false);
            }
            else {
                traverse_sender.traverse_root = res.assume_value();
                auto *next = new auto(monad::async::connect(
                    std::move(traverse_sender), TraverseReceiver{ctx}));
                next->initiate();
            }
            delete state;
        }
    };

    bool triedb_traverse(
        TriedbRoInner &db, ::rust::Slice<uint8_t const> const key,
        uint8_t const key_len_nibbles, uint64_t const block_id,
        Context *const ctx)
    {
        auto cursor =
            db.db.find(key_to_nibbles_view(key, key_len_nibbles), block_id);
        if (!cursor.has_value()) {
            return false;
        }
        TraverseMachineWithCallback machine(ctx, monad::mpt::NibblesView{});
        return db.db.traverse(cursor.value(), machine, block_id);
    }

    void triedb_async_ranged_get(
        TriedbRoInner &db, ::rust::Slice<uint8_t const> const prefix_key,
        uint8_t const prefix_key_len_nibbles,
        ::rust::Slice<uint8_t const> const min_key,
        uint8_t const min_key_len_nibbles,
        ::rust::Slice<uint8_t const> const max_key,
        uint8_t const max_key_len_nibbles, uint64_t const block_id,
        Context *const user)
    {
        auto const prefix =
            key_to_nibbles_view(prefix_key, prefix_key_len_nibbles);
        auto const min = key_to_nibbles_view(min_key, min_key_len_nibbles);
        auto const max = key_to_nibbles_view(max_key, max_key_len_nibbles);

        auto machine = std::make_unique<monad::mpt::RangedGetMachine>(
            min,
            max,
            [user](
                monad::mpt::NibblesView const k,
                monad::byte_string_view const v) {
                size_t const key_len_nibbles = k.nibble_size();
                assert((key_len_nibbles & 1) == 0);
                size_t const key_len_bytes = key_len_nibbles / 2;
                auto key_data = std::make_unique<uint8_t[]>(key_len_bytes);
                nibbles_to_bytes(key_data.get(), k, key_len_nibbles);

                ::rust::Slice<uint8_t const> key_slice{
                    key_data.get(), key_len_bytes};
                ::rust::Slice<uint8_t const> value_slice{v.data(), v.size()};
                traverse_value_callback(user, key_slice, value_slice);
            });

        auto *state = new auto(monad::async::connect(
            monad::mpt::make_get_node_sender(&db.async_ctx, prefix, block_id),
            GetRootForTraverseReceiver{
                monad::mpt::make_traverse_sender(
                    &db.async_ctx, {}, std::move(machine), block_id),
                user}));
        state->initiate();
    }

    void triedb_async_traverse(
        TriedbRoInner &db, ::rust::Slice<uint8_t const> const key,
        uint8_t const key_len_nibbles, uint64_t const block_id,
        Context *const ctx)
    {
        auto const prefix = key_to_nibbles_view(key, key_len_nibbles);
        auto machine = std::make_unique<TraverseMachineWithCallback>(
            ctx, monad::mpt::NibblesView{});
        auto *state = new auto(monad::async::connect(
            monad::mpt::make_get_node_sender(&db.async_ctx, prefix, block_id),
            GetRootForTraverseReceiver{
                monad::mpt::make_traverse_sender(
                    &db.async_ctx, {}, std::move(machine), block_id),
                ctx}));
        state->initiate();
    }

    std::unique_ptr<std::vector<monad::staking::Validator>> triedb_read_valset(
        TriedbRoInner &db, size_t const block_num,
        uint64_t const requested_epoch)
    {
        auto ret =
            monad::staking::read_valset(db.db, block_num, requested_epoch);
        if (!ret.has_value()) {
            return nullptr;
        }
        return std::make_unique<std::vector<monad::staking::Validator>>(
            std::move(ret).value());
    }

} // namespace monad::rust
