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

#include <category/core/bytes.hpp>
#include <category/execution/ethereum/block_hash_buffer.hpp>
#include <category/execution/ethereum/chain/chain.hpp>
#include <category/execution/ethereum/core/block.hpp>
#include <category/execution/ethereum/core/receipt.hpp>
#include <category/execution/ethereum/core/transaction.hpp>
#include <category/execution/ethereum/evmc_host.hpp>
#include <category/execution/ethereum/process_requests.hpp>
#include <category/execution/ethereum/state3/state.hpp>
#include <category/execution/ethereum/trace/call_tracer.hpp>
#include <category/execution/ethereum/transaction_gas.hpp>
#include <category/execution/ethereum/validate_block.hpp>
#include <category/vm/evm/explicit_traits.hpp>
#include <category/vm/evm/traits.hpp>

#include <silkpre/sha256.h>

#include <boost/outcome/success_failure.hpp>
#include <boost/outcome/try.hpp>
#include <intx/intx.hpp>

#include <cstddef>
#include <span>

using BOOST_OUTCOME_V2_NAMESPACE::success;

MONAD_ANONYMOUS_NAMESPACE_BEGIN

template <Traits traits>
Result<byte_string> system_call(
    Chain const &chain, State &state, BlockHashBuffer const &block_hash_buffer,
    BlockHeader const &header, Address const &contract_address,
    ChainContext<traits> const &chain_ctx)
{
    constexpr auto SYSTEM_ADDRESS =
        0xfffffffffffffffffffffffffffffffffffffffe_address;

    // Per EIP-7002/EIP-7251: if there is no code at the predeploy address,
    // the block MUST be marked invalid.
    auto const hash = state.get_code_hash(contract_address);
    if (MONAD_UNLIKELY(hash == NULL_HASH)) {
        return BlockError::SystemCallMissingCode;
    }
    auto const code = state.read_code(hash);

    evmc_tx_context const tx_context = {
        .tx_gas_price = {},
        .tx_origin = SYSTEM_ADDRESS,
        .block_coinbase = header.beneficiary,
        .block_number = static_cast<int64_t>(header.number),
        .block_timestamp = static_cast<int64_t>(header.timestamp),
        .block_gas_limit = static_cast<int64_t>(header.gas_limit),
        .block_prev_randao = header.difficulty
                                 ? to_bytes(to_big_endian(header.difficulty))
                                 : header.prev_randao,
        .chain_id = to_bytes(to_big_endian(chain.get_chain_id())),
        .block_base_fee =
            to_bytes(to_big_endian(header.base_fee_per_gas.value_or(0))),
        .blob_base_fee = to_bytes(to_big_endian(get_base_fee_per_blob_gas(
            header.excess_blob_gas.value_or(0),
            chain.get_blob_schedule(header.number, header.timestamp)
                .base_fee_update_fraction))),
        .blob_hashes = nullptr,
        .blob_hashes_count = 0,
        .initcodes = nullptr,
        .initcodes_count = 0,
    };

    auto msg_memory = state.vm().message_memory_ref();
    evmc_message const msg = {
        .kind = EVMC_CALL,
        .flags = 0,
        .depth = 0,
        .gas = 30'000'000, // as per eip-7002, eip-7251
        .recipient = contract_address,
        .sender = SYSTEM_ADDRESS,
        .input_data = nullptr,
        .input_size = 0,
        .value = {},
        .create2_salt = {},
        .code_address = contract_address,
        .memory_handle = msg_memory.get(),
        .memory = msg_memory.get(),
        .memory_capacity = state.vm().message_memory_capacity(),
    };

    state.access_account(contract_address);

    NoopCallTracer noop_tracer;
    trace::StateTracer noop_state_tracer = std::monostate{};
    Transaction const empty_tx{};
    EvmcHost<traits> host{
        noop_tracer,
        noop_state_tracer,
        tx_context,
        block_hash_buffer,
        state,
        empty_tx,
        header.base_fee_per_gas,
        0,
        chain_ctx};

    // We intentionally invoke the VM directly: system calls must not go
    // through the regular call path which does state push/pop -- a revert
    // from call()'s post_call would roll back the system contract's state
    // changes, whereas per EIP-7002/EIP-7251 a failed system call must
    // invalidate the entire block instead.
    auto const result =
        state.vm().template execute<traits>(host, &msg, hash, code);

    // "if the call fails or returns an error, the block MUST be invalidated"
    if (MONAD_UNLIKELY(result.status_code != EVMC_SUCCESS)) {
        return BlockError::SystemCallFailed;
    }

    return byte_string(
        result.output_data, result.output_data + result.output_size);
}

// EIP-6110 mainnet deposit contract.
// TODO: lift to Chain virtual once non-mainnet networks are exercised.
constexpr auto DEPOSIT_CONTRACT_ADDRESS =
    0x00000000219ab540356cbb839cbe05303d7705fa_address;

// keccak256("DepositEvent(bytes,bytes,bytes,bytes,bytes)")
constexpr bytes32_t DEPOSIT_EVENT_TOPIC = bytes32_t{
    0x649bbc62d0e31342afea4e5cd82d4049e7e1ee912fc0889aa790803be39038c5_bytes32};

// Extract per-deposit request bytes from a single DepositEvent log's ABI data.
// The deposit contract always emits the same fixed sizes, so the ABI layout is
// constant; see EIP-6110.
//
// log.data layout (576 bytes):
//   [  0.. 32) offset to pubkey            (=0xa0)
//   [ 32.. 64) offset to withdrawal_creds  (=0x100)
//   [ 64.. 96) offset to amount            (=0x140)
//   [ 96..128) offset to signature         (=0x180)
//   [128..160) offset to index             (=0x220)
//   [160..192) pubkey length (=48)
//   [192..240) pubkey (48 B)
//   [240..256) pubkey padding
//   [256..288) wc length (=32)
//   [288..320) wc (32 B)
//   [320..352) amount length (=8)
//   [352..360) amount (8 B, little-endian)
//   [360..384) amount padding
//   [384..416) signature length (=96)
//   [416..512) signature (96 B)
//   [512..544) index length (=8)
//   [544..552) index (8 B, little-endian)
//   [552..576) index padding
//
// EIP-6110 deposit request (192 B):
//   pubkey (48) || withdrawal_credentials (32) || amount (8 LE)
//      || signature (96) || index (8 LE)
bool append_deposit_from_log(byte_string &out, Receipt::Log const &log)
{
    constexpr size_t EXPECTED_DATA_LEN = 576;
    if (MONAD_UNLIKELY(log.data.size() != EXPECTED_DATA_LEN)) {
        return false;
    }
    auto const *d = log.data.data();
    out.insert(out.end(), d + 192, d + 192 + 48); // pubkey
    out.insert(out.end(), d + 288, d + 288 + 32); // withdrawal_credentials
    out.insert(out.end(), d + 352, d + 352 + 8); // amount
    out.insert(out.end(), d + 416, d + 416 + 96); // signature
    out.insert(out.end(), d + 544, d + 544 + 8); // index
    return true;
}

Result<byte_string>
extract_deposit_requests(std::span<Receipt const> const receipts)
{
    byte_string out;
    for (auto const &r : receipts) {
        // Failed transactions still emit their logs in revert-cleared form,
        // but the deposit contract's DepositEvent is only present on success
        // (only successful txs append logs to the receipt); no special-case
        // needed here.
        for (auto const &log : r.logs) {
            if (log.address != DEPOSIT_CONTRACT_ADDRESS) {
                continue;
            }
            if (log.topics.empty() || log.topics[0] != DEPOSIT_EVENT_TOPIC) {
                continue;
            }
            if (MONAD_UNLIKELY(!append_deposit_from_log(out, log))) {
                return BlockError::InvalidRequestsHash;
            }
        }
    }
    return out;
}

bytes32_t compute_requests_hash(
    byte_string const &deposit_output, byte_string const &withdrawal_output,
    byte_string const &consolidation_output)
{
    // at most 3 types * 32 bytes
    uint8_t inner_hashes_buf[96];
    size_t inner_hashes_len = 0;

    auto const hash_request = [&](uint8_t type, byte_string const &data) {
        // EIP-7685 flat requests encoding: empty request types are excluded
        // from the hash.
        if (data.empty()) {
            return;
        }
        byte_string buf;
        buf.reserve(1 + data.size());
        buf.push_back(type);
        buf.insert(buf.end(), data.begin(), data.end());
        silkpre_sha256(
            inner_hashes_buf + inner_hashes_len, buf.data(), buf.size(), true);
        inner_hashes_len += 32;
    };

    hash_request(0x00, deposit_output);
    hash_request(0x01, withdrawal_output);
    hash_request(0x02, consolidation_output);

    bytes32_t outer_hash;
    silkpre_sha256(outer_hash.bytes, inner_hashes_buf, inner_hashes_len, true);
    return outer_hash;
}

MONAD_ANONYMOUS_NAMESPACE_END

MONAD_NAMESPACE_BEGIN

template <Traits traits>
Result<bytes32_t> process_requests(
    Chain const &chain, State &state, BlockHashBuffer const &block_hash_buffer,
    BlockHeader const &header, std::span<Receipt const> const receipts,
    ChainContext<traits> const &chain_ctx)
{
    // EIP-6110: deposits are scraped from transaction receipt logs,
    // not produced by a system call.
    BOOST_OUTCOME_TRY(
        auto const deposit_output, extract_deposit_requests(receipts));

    // EIP-7002
    constexpr auto WITHDRAWAL_REQUEST_ADDRESS =
        0x00000961ef480eb55e80d19ad83579a64c007002_address;
    BOOST_OUTCOME_TRY(
        auto const withdrawal_output,
        system_call<traits>(
            chain,
            state,
            block_hash_buffer,
            header,
            WITHDRAWAL_REQUEST_ADDRESS,
            chain_ctx));

    // EIP-7251
    constexpr auto CONSOLIDATION_REQUEST_ADDRESS =
        0x0000bbddc7ce488642fb579f8b00f3a590007251_address;
    BOOST_OUTCOME_TRY(
        auto const consolidation_output,
        system_call<traits>(
            chain,
            state,
            block_hash_buffer,
            header,
            CONSOLIDATION_REQUEST_ADDRESS,
            chain_ctx));

    return compute_requests_hash(
        deposit_output, withdrawal_output, consolidation_output);
}

EXPLICIT_EVM_TRAITS(process_requests);

MONAD_NAMESPACE_END
