// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/eligibility_policy.h>

namespace numoneta::candidate {
// Accounting only. Caller must independently authenticate the parent UTXO,
// kernel, coinstake and block signatures, ordinary fees, and reward schedule.
// Never register this as a live consensus rule without those checks.
struct StakeClaim {
    std::vector<CAmount> eligibility;
    CAmount ordinary_issued;
    CAmount public_subsidy;
    CAmount development_subsidy;
    CAmount claimed_fees;
};

inline std::optional<StakeClaim> AccountStakeClaim(
    const CTransaction& stake, const Coin& principal,
    const OrdinaryReward& reward, const CScript& development_script,
    CAmount parent_issued, CAmount fees)
{
    using namespace profundus;
    if (stake.IsCoinBase() || stake.vin.size()!=1 || principal.IsSpent() ||
        !principal.ValidStakeEligibility() || principal.stake_eligible<=0 ||
        principal.stake_eligible>principal.out.nValue ||
        principal.out.nValue<=0 || principal.out.nValue>CAP ||
        principal.nHeight<RANDOMX_ACTIVATION_HEIGHT ||
        fees<0 || fees>CAP || reward.split.public_reward<0 ||
        reward.split.development<0 || development_script.empty() ||
        development_script.IsUnspendable()) return {};
    const size_t expected_outputs=reward.split.development>0?4:3;
    if (stake.vout.size()!=expected_outputs ||
        stake.vout[0].nValue!=0 || !stake.vout[0].scriptPubKey.IsUnspendable() ||
        stake.vout[1]!=principal.out ||
        principal.out.scriptPubKey.IsUnspendable() ||
        principal.out.scriptPubKey==development_script ||
        stake.vout[2].scriptPubKey==development_script ||
        stake.vout[2].scriptPubKey.IsUnspendable() ||
        stake.vout[2].nValue<0) return {};
    if (reward.split.development>0 &&
        (stake.vout[3].nValue!=reward.split.development ||
         stake.vout[3].scriptPubKey!=development_script)) return {};
    const auto limit=xnuva::amount::CheckedAdd(reward.split.public_reward,fees,CAP);
    if (!limit || stake.vout[2].nValue>*limit) return {};
    // Fees-first allocation matches the existing public mining reward
    // policy. Fees do not originate new eligibility.
    const CAmount claimed_fees=std::min(fees,stake.vout[2].nValue);
    const CAmount public_subsidy=stake.vout[2].nValue-claimed_fees;
    const MiningClaimAccounting claim{public_subsidy,reward.split.development,
        claimed_fees,reward.split.public_reward-public_subsidy,public_subsidy};
    const auto next=AccumulateMiningIssuance(parent_issued,claim,reward);
    if (!next) return {};
    const auto output_total=xnuva::amount::CheckedAdd(principal.out.nValue,
        stake.vout[2].nValue,CAP);
    if (!output_total || !xnuva::amount::CheckedAdd(*output_total,reward.split.development,CAP))
        return {};
    std::vector<CAmount> eligible(expected_outputs,0);
    eligible[1]=principal.stake_eligible;
    eligible[2]=public_subsidy;
    return StakeClaim{std::move(eligible),*next,public_subsidy,
        reward.split.development,claimed_fees};
}
} // namespace numoneta::candidate
