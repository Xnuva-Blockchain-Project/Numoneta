// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/policy.hpp>
#include <array>
#include <cstdint>
#include <optional>

namespace numoneta::candidate {
using EmissionAtoms = int64_t;
// Adapted from Uminta founding_emission.h, using NUMT's approved ordinary
// headroom only. Time is a block-height target, not a wall-clock guarantee.
inline constexpr EmissionAtoms EMISSION_BLOCKS = 256LL * 365 * 24 * 30;
inline constexpr EmissionAtoms EMISSION_PHASE_BLOCKS = EMISSION_BLOCKS / 6;
inline constexpr EmissionAtoms EMISSION_STEPS = 256;
inline constexpr EmissionAtoms EMISSION_STEP_BLOCKS = EMISSION_PHASE_BLOCKS / EMISSION_STEPS;
inline constexpr std::array<EmissionAtoms,6> EMISSION_WEIGHTS{1618,1000,618,382,236,146};
static_assert(EMISSION_BLOCKS == 67276800);
static_assert(EMISSION_STEP_BLOCKS * EMISSION_STEPS * 6 == EMISSION_BLOCKS);

// v*n may overflow int64; use exact quotient/remainder decomposition.
// All callers use 0 <= n <= d <= 327680 or the fixed step length.
constexpr EmissionAtoms EmissionFraction(EmissionAtoms v, EmissionAtoms n, EmissionAtoms d)
{
    return (v/d)*n + ((v%d)*n)/d;
}
constexpr EmissionAtoms EmissionStepPrefix(EmissionAtoms j, bool last)
{
    if (!last) return j*(1536-j);
    if (j<=192) return j*(2561-j)/2;
    const auto k=j-192;
    return 192*(2561-192)/2 + 17*k*(129-k)/2;
}
// Number of forward blocks already scheduled (zero at historical boundary).
constexpr std::optional<EmissionAtoms> ScheduledForwardGross(EmissionAtoms count)
{
    using namespace profundus;
    if (count<0) return {};
    if (count>=EMISSION_BLOCKS) return FUTURE;
    const auto phase=count/EMISSION_PHASE_BLOCKS;
    const auto offset=count%EMISSION_PHASE_BLOCKS;
    EmissionAtoms prefix=0;
    for (EmissionAtoms i=0;i<phase;++i) prefix+=EMISSION_WEIGHTS[i];
    const auto before=EmissionFraction(FUTURE,prefix,4000);
    const auto end=EmissionFraction(FUTURE,prefix+EMISSION_WEIGHTS[phase],4000);
    const bool last=phase==5;
    const auto step=offset/EMISSION_STEP_BLOCKS;
    const auto within=offset%EMISSION_STEP_BLOCKS;
    const auto total=EmissionStepPrefix(EMISSION_STEPS,last);
    const auto low=EmissionFraction(end-before,EmissionStepPrefix(step,last),total);
    const auto high=EmissionFraction(end-before,EmissionStepPrefix(step+1,last),total);
    return before+low+EmissionFraction(high-low,within,EMISSION_STEP_BLOCKS);
}

struct EmissionCeilings {
    EmissionAtoms work{0}, stake{0}, development{0};
    bool operator==(const EmissionCeilings&) const = default;
};
constexpr std::optional<EmissionCeilings> ForwardCategoryCeilings(EmissionAtoms count)
{
    const auto gross=ScheduledForwardGross(count);
    if (!gross) return {};
    const auto development=*gross/20;
    const auto public_budget=*gross-development;
    const auto work=EmissionFraction(public_budget,618,1000);
    return EmissionCeilings{work,public_budget-work,development};
}
// Category caps are not independent mint authorisations; the native caller
// must supply actual authenticated branch counters and actual gross claim.
// No unused allowance is transferred between categories.
constexpr bool ForwardClaimWithinCeilings(EmissionAtoms count, bool stake,
    const EmissionCeilings& prior, EmissionAtoms public_subsidy, EmissionAtoms development)
{
    using namespace profundus;
    const auto ceiling=ForwardCategoryCeilings(count);
    const auto before=ForwardCategoryCeilings(count-1);
    const auto gross=ScheduledForwardGross(count);
    const auto old_gross=ScheduledForwardGross(count-1);
    if (!ceiling || !before || !gross || !old_gross || prior.work<0 || prior.stake<0 ||
        prior.development<0 || prior.work>before->work || prior.stake>before->stake ||
        prior.development>before->development || public_subsidy<0 || development<0 ||
        public_subsidy>*gross-*old_gross || development>*gross-*old_gross-public_subsidy ||
        development!=(public_subsidy+development)/20) return false;
    return development<=ceiling->development-prior.development &&
        public_subsidy<=(stake?ceiling->stake-prior.stake:ceiling->work-prior.work);
}
// Maximum gross subsidy a particular proof can claim at this height.
// Binary search the monotone exact 5% split; no carry-over gross allowance.
constexpr std::optional<EmissionAtoms> MaxForwardProofClaim(EmissionAtoms count,
    bool stake,const EmissionCeilings& prior)
{
    const auto gross=ScheduledForwardGross(count);
    const auto old=ScheduledForwardGross(count-1);
    if (!gross || !old || !ForwardClaimWithinCeilings(count,stake,prior,0,0)) return {};
    EmissionAtoms low=0,high=*gross-*old;
    while (low<high) {
        const auto mid=low+(high-low+1)/2;
        const auto dev=mid/20;
        if (ForwardClaimWithinCeilings(count,stake,prior,mid-dev,dev)) low=mid;
        else high=mid-1;
    }
    return low;
}
static_assert(*ScheduledForwardGross(0)==0);
static_assert(*ScheduledForwardGross(1)==670555235);
static_assert(*ScheduledForwardGross(EMISSION_BLOCKS)==profundus::FUTURE);
static_assert(*ScheduledForwardGross(EMISSION_BLOCKS+1)==profundus::FUTURE);
} // namespace numoneta::candidate
