// SPDX-License-Identifier: MIT
#pragma once
#include <coins.h>
#include <primitives/block.h>
#include <undo.h>
#include <numoneta/forward_policy.h>
#include <numoneta/hrr/entitlement_accounting.hpp>

namespace numoneta::candidate {
static_assert(hrr::kCap == profundus::CAP);
static_assert(hrr::kReserve == profundus::RESERVE);
static_assert(hrr::kOrdinaryCap == profundus::ORDINARY_CAP);
static_assert(hrr::MatchesBoundary(historical::GENESIS, historical::TIP_HEIGHT, historical::TIP));
static_assert(!hrr::kProductionClaimsEnabled && !profundus::POS_ACTIVATION);

// Reuse the existing staged transfer allocation. Native callers supply the
// actual spent coins, or their authenticated undo records during rollforward.
// This does not select a staking reward, activate consensus, or classify a
// coinbase/restitution output as newly issued eligible value.
inline std::optional<std::vector<CAmount>> TransferEligibility(
    const CTransaction& tx, std::span<const Coin> spent)
{
    if (tx.IsCoinBase() || spent.size() != tx.vin.size()) return std::nullopt;
    std::vector<profundus::Value> inputs;
    inputs.reserve(spent.size());
    for (const auto& coin : spent) {
        if (coin.IsSpent() || !coin.ValidStakeEligibility()) return std::nullopt;
        inputs.push_back({coin.out.nValue, coin.stake_eligible});
    }
    std::vector<CAmount> outputs;
    outputs.reserve(tx.vout.size());
    for (const auto& out : tx.vout) outputs.push_back(out.nValue);
    const auto allocated = profundus::Allocate(inputs, outputs);
    if (!allocated) return std::nullopt;
    std::vector<CAmount> result;
    result.reserve(allocated->size());
    for (const auto& output : *allocated) result.push_back(output.eligible);
    return result;
}

// Reconstruct fees from authenticated block undo, including intra-block spends.
// The same calculation is used during connection and interrupted flush recovery.
// It deliberately makes no decision about the attribution of a partial coinbase claim.
inline std::optional<CAmount> FeesFromUndo(const CBlock& block, const CBlockUndo& undo)
{
    if (block.vtx.empty() || !block.vtx[0]->IsCoinBase() ||
        undo.vtxundo.size() != block.vtx.size() - 1) return std::nullopt;
    CAmount fees{0};
    for (size_t i = 1; i < block.vtx.size(); ++i) {
        const auto& tx = *block.vtx[i];
        const auto& spent = undo.vtxundo[i - 1].vprevout;
        if (tx.IsCoinBase() || spent.size() != tx.vin.size()) return std::nullopt;
        CAmount input{0}, output{0};
        for (const auto& coin : spent) {
            if (coin.IsSpent() || !coin.ValidStakeEligibility() || coin.out.nValue < 0)
                return std::nullopt;
            const auto sum = xnuva::amount::CheckedAdd(input, coin.out.nValue, profundus::CAP);
            if (!sum) return std::nullopt;
            input = *sum;
        }
        for (const auto& out : tx.vout) {
            if (out.nValue < 0) return std::nullopt;
            const auto sum = xnuva::amount::CheckedAdd(output, out.nValue, profundus::CAP);
            if (!sum) return std::nullopt;
            output = *sum;
        }
        if (output > input) return std::nullopt;
        const auto sum = xnuva::amount::CheckedAdd(fees, input - output, profundus::CAP);
        if (!sum) return std::nullopt;
        fees = *sum;
    }
    return fees;
}

// Fees-first attribution of actual claims. The required development output
// never carries eligibility. Consume fees in serialized public output order;
// only the remaining claimed public subsidy originates eligible value.
inline std::optional<std::vector<CAmount>> MiningRewardEligibility(
    const CTransaction& coinbase, const OrdinaryReward& reward,
    const CScript& recipient, CAmount fees)
{
    if (fees < 0 || reward.split.public_reward < 0 || reward.split.development < 0 ||
        !CheckDevelopmentPayout(coinbase, reward, recipient)) return std::nullopt;
    const auto limit = xnuva::amount::CheckedAdd(reward.split.public_reward, fees, profundus::CAP);
    if (!limit) return std::nullopt;
    CAmount public_claim{0};
    std::vector<CAmount> result(coinbase.vout.size(), 0);
    for (size_t i = 0; i < coinbase.vout.size(); ++i) {
        const CAmount value = coinbase.vout[i].nValue;
        if (value < 0) return std::nullopt;
        if (i == 1 && reward.split.development > 0) continue;
        const auto total = xnuva::amount::CheckedAdd(public_claim, value, *limit);
        if (!total) return std::nullopt;
        public_claim = *total;
        const CAmount fee_claim = std::min(fees, value);
        fees -= fee_claim;
        result[i] = value - fee_claim;
    }
    return result;
}

struct ProducerValues {
    profundus::Value producer;
    profundus::Value development;
    profundus::Amount cumulative_ordinary;
};

// Candidate reward provenance only. The caller must authenticate fees,
// scheduled subsidy, production type and recipient independently. Fees
// carry zero new eligibility; the new public subsidy alone originates it.
inline constexpr std::optional<ProducerValues> PreviewProducerValues(
    int height, profundus::Amount issued, profundus::Amount subsidy,
    profundus::Amount fees)
{
    const auto reward = OrdinarySubsidy(height, issued, subsidy);
    if (!reward) return std::nullopt;
    const auto total = xnuva::amount::CheckedAdd(reward->split.public_reward, fees, profundus::CAP);
    if (!total) return std::nullopt;
    return ProducerValues{{*total, reward->split.public_reward},
        {reward->split.development, 0}, reward->cumulative_ordinary};
}

struct RestitutionValues {
    hrr::AccountingState accounting;
    std::vector<profundus::Value> outputs;
};

// Laboratory accounting preview only; NOT evidence/ownership verification.
// Every entitlement in this preview has zero eligible value. No transaction
// creation, persistence, activation or admission of real claims.
inline std::optional<RestitutionValues> PreviewRestitutionValues(
    int height, const hrr::AccountingState& before,
    const std::vector<hrr::CandidateEntitlement>& batch)
{
    if (height < RANDOMX_ACTIVATION_HEIGHT ||
        before.totals.ordinary_issued < profundus::HISTORICAL) return std::nullopt;
    auto next = hrr::PreviewAccounting(before, batch);
    if (!next) return std::nullopt;
    std::vector<profundus::Value> outputs;
    outputs.reserve(batch.size());
    for (const auto& item : batch) outputs.push_back({item.exact_amount, 0});
    return RestitutionValues{std::move(*next), std::move(outputs)};
}
} // namespace numoneta::candidate
