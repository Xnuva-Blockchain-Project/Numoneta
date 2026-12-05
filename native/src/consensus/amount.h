// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_CONSENSUS_AMOUNT_H
#define BITCOIN_CONSENSUS_AMOUNT_H

#include <cstdint>
#include <numoneta/historical.hpp>
#include <numoneta/policy.hpp>
#include <consensus/amount_arithmetic.h>

/** Amount in satoshis (Can be negative) */
typedef int64_t CAmount;

/** The amount of satoshis in one BTC. */
static constexpr CAmount COIN = 100000000;

/** No amount larger than this (in satoshi) is valid.
 *
 * Note that this constant is *not* the total money supply, which in Bitcoin
 * currently happens to be less than 21,000,000 BTC for various reasons, but
 * rather a sanity check. As this sanity check is used by consensus-critical
 * validation code, the exact value of the MAX_MONEY constant is consensus
 * critical; in unusual circumstances like a(nother) overflow bug that allowed
 * for the creation of coins out of thin air modification could lead to a fork.
 * */
// Context-free storage, wallet and transaction envelope. This is not an
// issuance authorisation. Historical block connection retains the exact old
// bound; forward issuance remains separately limited by ordinary and HRR rules.
static constexpr CAmount HISTORICAL_MAX_MONEY = numoneta::historical::MAX_MONEY;
static constexpr CAmount MAX_MONEY = numoneta::profundus::CAP;
static_assert(MAX_MONEY >= HISTORICAL_MAX_MONEY);
inline constexpr CAmount MoneyLimitForHeight(bool historical_network, bool forward_enabled, int height) noexcept
{
    return historical_network && (!forward_enabled || height <= numoneta::historical::TIP_HEIGHT)
        ? HISTORICAL_MAX_MONEY : MAX_MONEY;
}
static_assert(COIN == numoneta::historical::COIN);
inline bool MoneyRange(const CAmount& nValue) { return xnuva::amount::InRange(nValue, MAX_MONEY); }

#endif // BITCOIN_CONSENSUS_AMOUNT_H
