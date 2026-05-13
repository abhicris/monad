// Copyright (C) 2025 Category Labs, Inc.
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

#include <category/execution/ethereum/chain/ethereum_mainnet.hpp>

#include <category/core/config.hpp>
#include <category/core/hex.hpp>
#include <category/core/int.hpp>
#include <category/core/likely.h>
#include <category/core/result.hpp>
#include <category/execution/ethereum/chain/chain.hpp>
#include <category/execution/ethereum/chain/ethereum_mainnet_alloc.hpp>
#include <category/execution/ethereum/core/block.hpp>
#include <category/execution/ethereum/core/fmt/bytes_fmt.hpp>
#include <category/execution/ethereum/execute_transaction.hpp>
#include <category/execution/ethereum/precompiles.hpp>
#include <category/execution/ethereum/state3/state.hpp>
#include <category/execution/ethereum/validate_block.hpp>
#include <category/execution/ethereum/validate_transaction.hpp>

#include <evmc/evmc.h>

#include <boost/outcome/config.hpp>
#include <boost/outcome/success_failure.hpp>
#include <boost/outcome/try.hpp>

#include <limits>

MONAD_NAMESPACE_BEGIN

using BOOST_OUTCOME_V2_NAMESPACE::success;

uint256_t EthereumMainnet::get_chain_id() const
{
    return 1;
};

evmc_revision EthereumMainnet::get_revision(
    uint64_t const block_number, uint64_t const timestamp) const
{
    // Osaka (Fusaka) activation timestamp on mainnet:
    //   1764798551 = 2025-12-03 21:49:11 UTC (block 23935694)
    if (timestamp >= 1764798551) {
        return EVMC_OSAKA;
    }
    // Prague (Pectra) activation timestamp on mainnet:
    //   1746612311 = 2025-05-07 10:05:11 UTC (block 22431084)
    else if (timestamp >= 1746612311) {
        return EVMC_PRAGUE;
    }
    else if (MONAD_LIKELY(timestamp >= 1710338135)) {
        return EVMC_CANCUN;
    }
    else if (timestamp >= 1681338455) {
        return EVMC_SHANGHAI;
    }
    else if (block_number >= 15537394) {
        return EVMC_PARIS;
    }
    else if (block_number >= 12965000) {
        return EVMC_LONDON;
    }
    else if (block_number >= 12244000) {
        return EVMC_BERLIN;
    }
    else if (block_number >= 9069000) {
        return EVMC_ISTANBUL;
    }
    else if (block_number >= 7280000) {
        return EVMC_PETERSBURG;
    }
    else if (block_number >= 4370000) {
        return EVMC_BYZANTIUM;
    }
    else if (block_number >= 2675000) {
        return EVMC_SPURIOUS_DRAGON;
    }
    else if (block_number >= 2463000) {
        return EVMC_TANGERINE_WHISTLE;
    }
    MONAD_ASSERT(false, "unsupported fork");
}

BlobSchedule EthereumMainnet::get_blob_schedule(
    uint64_t const, uint64_t const timestamp) const
{
    // EIP-7892 Blob Parameter Only (BPO) sub-forks within Fusaka raise
    // {target, max, baseFeeUpdateFraction} at specific timestamps without
    // a new EVM revision. Values from go-ethereum/params/config.go.
    //
    // BPO2: 2026-01-07 01:01:11 UTC
    if (timestamp >= 1767747671) {
        return {14, 21, 11684671};
    }
    // BPO1: 2025-12-09 14:21:11 UTC
    if (timestamp >= 1765290071) {
        return {10, 15, 8346193};
    }
    // Prague / Osaka activation (EIP-7691)
    if (timestamp >= 1746612311) {
        return {6, 9, 5007716};
    }
    // Cancun activation
    if (timestamp >= 1710338135) {
        return {3, 6, 3338477};
    }
    // Pre-Cancun: no blobs.
    return {0, 0, 1};
}

GenesisState EthereumMainnet::get_genesis_state() const
{
    BlockHeader header;
    header.difficulty = 17179869184;
    header.gas_limit = 5000;
    intx::be::unsafe::store<uint64_t>(header.nonce.data(), 66);
    header.extra_data = from_hex("0x11bbe8db4e347b4e8c937c1c8370e4b5ed33a"
                                 "db3db69cbdb7a38e1e50b1b82fa")
                            .value();
    return {header, ETHEREUM_MAINNET_ALLOC};
}

MONAD_NAMESPACE_END
