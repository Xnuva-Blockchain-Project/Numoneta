// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/hybrid_history.h>
#include <numoneta/hybrid_record.h>

namespace numoneta::candidate {
// Explicit candidate profile; no implicit donor monetary or timing constants.
// Same-proof damped retarget arithmetic follows Uminta founding_hybrid.cpp.
struct HybridDifficulty {
    uint256 work_limit, stake_limit;
    uint32_t initial_work_bits{0}, initial_stake_bits{0};
    uint32_t bootstrap_work_spacing{0}, work_spacing{0}, stake_spacing{0};
    uint32_t retarget_intervals{0};
    bool Valid() const
    {
        const auto canonical=[](uint32_t bits,const uint256& limit) {
            const auto target=DeriveTarget(bits,limit);
            return target && target->GetCompact()==bits;
        };
        return bootstrap_work_spacing && work_spacing && stake_spacing &&
            retarget_intervals>=2 && retarget_intervals<=1024 &&
            canonical(initial_work_bits,work_limit) &&
            canonical(initial_stake_bits,stake_limit);
    }
};
// Construct from the NUMT-specific selected settings, not donor genesis.
inline std::optional<HybridDifficulty> ConfiguredHybridDifficulty(const Consensus::Params& params)
{
    if (!params.numoneta_historical || !params.numoneta_forward) return {};
    HybridDifficulty result{params.numoneta_forward_pow_limit,params.numoneta_stake_limit,
        params.numoneta_forward_initial_bits,params.numoneta_initial_stake_bits,
        params.numoneta_forward_spacing,params.numoneta_work_lane_spacing,
        params.numoneta_stake_lane_spacing,params.numoneta_stake_retarget_intervals};
    if (!result.Valid()) return {};
    return result;
}
inline std::optional<StakeKernelPolicy> ConfiguredStakePolicy(const Consensus::Params& params)
{
    if (!ConfiguredHybridDifficulty(params) || params.numoneta_minimum_eligible<=0 ||
        !params.numoneta_stake_maturity) return {};
    return StakeKernelPolicy{params.numoneta_stake_limit,params.numoneta_minimum_eligible,
        params.numoneta_stake_maturity,params.numoneta_stake_timestamp_mask};
}
inline uint32_t CompactHybridTarget(boost::multiprecision::cpp_int value)
{
    uint256 bytes;
    for (unsigned i=0;i<32;++i) {
        bytes.data()[i]=static_cast<unsigned char>(static_cast<unsigned>(value & 255));
        value >>= 8;
    }
    return UintToArith256(bytes).GetCompact();
}
inline std::optional<uint32_t> NextHybridBits(const HybridDifficulty& policy,
    const HybridRecord& parent,bool stake,CAmount minimum_eligible)
{
    using Wide=boost::multiprecision::cpp_int;
    if (!policy.Valid() || !parent.WellFormed() || minimum_eligible<=0 ||
        minimum_eligible>profundus::FUTURE) return {};
    const auto& h=parent.history;
    if (stake && !h.work.count) return {};
    const auto& lane=stake?h.stake:h.work;
    const auto& limit=stake?policy.stake_limit:policy.work_limit;
    const auto bits=lane.count?lane.last_bits:
        (stake?policy.initial_stake_bits:policy.initial_work_bits);
    const auto prior=DeriveTarget(bits,limit);
    if (!prior || prior->GetCompact()!=bits) return {};
    Wide target=StakeNumeric(StakeBytes(ArithToUint256(*prior)));
    if (lane.count>=2) {
        const int64_t spacing=stake?policy.stake_spacing:
            (h.stake.count?policy.work_spacing:policy.bootstrap_work_spacing);
        const int64_t elapsed=std::clamp(int64_t{lane.last_time}-lane.prior_time,
            std::max<int64_t>(1,spacing/4),spacing*4);
        const int64_t n=policy.retarget_intervals;
        target *= (n-1)*spacing+2*elapsed;
        target /= (n+1)*spacing;
        target=std::max(Wide{1},std::min(target,StakeNumeric(StakeBytes(limit))));
    }
    if (stake) {
        // Only forward ordinary issuance can originate eligibility.
        // Bound every stake target, including the first two samples.
        const CAmount upper=std::max(minimum_eligible,h.ordinary_issued-profundus::HISTORICAL);
        const Wide safe=((Wide{1}<<256)-1)/upper;
        target=std::min(target,safe);
    }
    if (target<=0) return {};
    const auto result=CompactHybridTarget(target);
    const auto decoded=DeriveTarget(result,limit);
    if (!decoded || decoded->GetCompact()!=result) return {};
    return result;
}
} // namespace numoneta::candidate
