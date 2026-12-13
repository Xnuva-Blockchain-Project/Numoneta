// SPDX-License-Identifier: MIT
#pragma once
#include <arith_uint256.h>
#include <chain.h>
#include <consensus/consensus.h>
#include <coins.h>
#include <numoneta/forward_policy.h>
#include <xnuva/pos.hpp>
#include <boost/multiprecision/cpp_int.hpp>
#include <algorithm>

namespace numoneta::candidate {
// Native selective kernel adapter. No block admission, reward selection,
// proof serialization or production activation is provided here.
struct StakeKernelPolicy {
    uint256 target_limit;
    CAmount minimum_eligible;
    uint32_t maturity_blocks;
    uint32_t timestamp_mask;
};
inline xnuva::pos::Hash StakeBytes(const uint256& hash)
{
    xnuva::pos::Hash out{};
    std::copy(hash.begin(),hash.end(),out.begin());
    return out;
}
inline boost::multiprecision::cpp_int StakeNumeric(const xnuva::pos::Hash& bytes)
{
    boost::multiprecision::cpp_int out{0};
    for (auto it=bytes.rbegin();it!=bytes.rend();++it) {
        out <<= 8;
        out |= *it;
    }
    return out;
}
inline uint256 NextStakeModifier(const uint256& kernel,const uint256& previous)
{
    const auto bytes=xnuva::pos::modifier(StakeBytes(kernel),StakeBytes(previous));
    uint256 out;
    std::copy(bytes.begin(),bytes.end(),out.begin());
    return out;
}
inline bool CheckSelectiveKernel(const StakeKernelPolicy& policy,
    const CBlockIndex& parent,const CCoinsViewCache& parent_view,
    const COutPoint& point,const uint256& authenticated_modifier,
    uint32_t candidate_time,uint32_t expected_bits)
{
    if (!parent.phashBlock || parent.nHeight < RANDOMX_ACTIVATION_HEIGHT ||
        parent_view.GetBestBlock()!=parent.GetBlockHash() ||
        policy.minimum_eligible<=0 || !MoneyRange(policy.minimum_eligible) ||
        !policy.maturity_blocks || candidate_time<=parent.GetMedianTimePast() ||
        !xnuva::pos::timestamp(candidate_time,candidate_time,true,policy.timestamp_mask)) return false;
    const auto coin=parent_view.GetCoin(point);
    if (!coin || coin->IsSpent() || !coin->ValidStakeEligibility() ||
        coin->stake_eligible<policy.minimum_eligible ||
        coin->stake_eligible>coin->out.nValue || !MoneyRange(coin->stake_eligible) ||
        coin->nHeight<RANDOMX_ACTIVATION_HEIGHT ||
        coin->nHeight>static_cast<uint32_t>(parent.nHeight) ||
        int64_t{parent.nHeight}+1-coin->nHeight<policy.maturity_blocks ||
        (coin->IsCoinBase() && !CoinbaseMature(true,coin->nHeight,int64_t{parent.nHeight}+1))) return false;
    const auto* origin=parent.GetAncestor(static_cast<int>(coin->nHeight));
    if (!origin || candidate_time<origin->nTime) return false;
    const auto target=DeriveTarget(expected_bits,policy.target_limit);
    if (!target || target->GetCompact()!=expected_bits) return false;
    const xnuva::pos::Kernel kernel{StakeBytes(authenticated_modifier),origin->nTime,
        StakeBytes(point.hash.ToUint256()),point.n,candidate_time};
    // Match Uminta's checked wide arithmetic, never the legacy wrapping
    // multiplication and never the entire mixed-provenance UTXO value.
    const boost::multiprecision::cpp_int weighted=
        StakeNumeric(StakeBytes(ArithToUint256(*target)))*coin->stake_eligible;
    const boost::multiprecision::cpp_int max=(boost::multiprecision::cpp_int{1}<<256)-1;
    return weighted<=max && StakeNumeric(xnuva::pos::digest(kernel))<=weighted;
}
} // namespace numoneta::candidate
