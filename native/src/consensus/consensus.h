// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_CONSENSUS_CONSENSUS_H
#define BITCOIN_CONSENSUS_CONSENSUS_H

#include <cstdint>
#include <cstdlib>
#include <numoneta/historical.hpp>

/** The maximum allowed size for a serialized block, in bytes (only for buffer size limits) */
static const unsigned int MAX_BLOCK_SERIALIZED_SIZE = 4000000;
/** The maximum allowed weight for a block, see BIP 141 (network rule) */
static const unsigned int MAX_BLOCK_WEIGHT = 4000000;
/** The maximum allowed number of signature check operations in a block (network rule) */
static const int64_t MAX_BLOCK_SIGOPS_COST = 80000;
/** Coinbase transaction outputs can only be spent after this number of new blocks (network rule) */
// Historical AMLToken maturity; future changes require explicit consensus activation.
static const int COINBASE_MATURITY = numoneta::historical::MATURITY;
namespace numoneta {
inline constexpr int FORWARD_COINBASE_MATURITY = 256;
// The origin, not the spending height, selects the rule. No retrospective
// extension of historical coinbase locks when the network revives.
inline constexpr int CoinbaseMaturityForOrigin(bool forward_profile, int64_t origin_height)
{
    return forward_profile && origin_height > historical::TIP_HEIGHT
        ? FORWARD_COINBASE_MATURITY : historical::MATURITY;
}
inline constexpr bool CoinbaseMature(bool forward_profile, int64_t origin_height, int64_t spend_height)
{
    return origin_height >= 0 && spend_height >= origin_height &&
        spend_height-origin_height >= CoinbaseMaturityForOrigin(forward_profile,origin_height);
}
} // namespace numoneta

static const int WITNESS_SCALE_FACTOR = 4;

static const size_t MIN_TRANSACTION_WEIGHT = WITNESS_SCALE_FACTOR * 60; // 60 is the lower bound for the size of a valid serialized CTransaction
static const size_t MIN_SERIALIZABLE_TRANSACTION_WEIGHT = WITNESS_SCALE_FACTOR * 10; // 10 is the lower bound for the size of a serialized CTransaction

/** Flags for nSequence and nLockTime locks */
/** Interpret sequence numbers as relative lock-time constraints. */
static constexpr unsigned int LOCKTIME_VERIFY_SEQUENCE = (1 << 0);

/**
 * Maximum number of seconds that the timestamp of the first
 * block of a difficulty adjustment period is allowed to
 * be earlier than the last block of the previous period (BIP94).
 */
static constexpr int64_t MAX_TIMEWARP = 600;

#endif // BITCOIN_CONSENSUS_CONSENSUS_H
