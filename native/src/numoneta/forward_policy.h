// SPDX-License-Identifier: MIT
#ifndef NUMONETA_FORWARD_POLICY_H
#define NUMONETA_FORWARD_POLICY_H

#include <arith_uint256.h>
#include <consensus/amount_arithmetic.h>
#include <numoneta/policy.hpp>
#include <numoneta/pow_policy.h>
#include <pow.h>
#include <uint256.h>
#include <cstdint>
#include <limits>
#include <optional>

namespace numoneta::candidate {
// No defaults: this is a laboratory parameter set, never an operator-editable
// live consensus setting. Values need explicit monetary/security approval.
struct Difficulty {
    uint256 pow_limit;
    uint32_t initial_bits;
    uint32_t spacing;
    uint32_t half_life;
};

// First revival block uses an explicit initial target. Later candidates use
// the first revival block as an ASERT anchor. The caller must authenticate
// the parent and anchor on the same branch; this arithmetic does not do so.
// Time of the first revival block excludes the historic chain's dormant gap.
inline std::optional<uint32_t> NextBits(int height, uint32_t parent_time,
    std::optional<uint32_t> first_revival_time, const Difficulty& policy)
{
    if (height < RANDOMX_ACTIVATION_HEIGHT || !policy.spacing || !policy.half_life)
        return std::nullopt;
    const auto initial = DeriveTarget(policy.initial_bits, policy.pow_limit);
    if (!initial || initial->GetCompact() != policy.initial_bits) return std::nullopt;
    if (height == RANDOMX_ACTIVATION_HEIGHT) {
        if (first_revival_time) return std::nullopt;
        return policy.initial_bits;
    }
    if (!first_revival_time) return std::nullopt;
    if (height == RANDOMX_ACTIVATION_HEIGHT + 1 &&
        parent_time != *first_revival_time) return std::nullopt;
    const int64_t elapsed = int64_t{parent_time} - int64_t{*first_revival_time}
                            + int64_t{policy.spacing};
    const int64_t distance = int64_t{height} - RANDOMX_ACTIVATION_HEIGHT - 1;
    // Bound multiplication and ASERT's existing fixed-point preconditions.
    if (distance + 1 > std::numeric_limits<int64_t>::max() / policy.spacing)
        return std::nullopt;
    const int64_t ideal = int64_t{policy.spacing} * (distance + 1);
    constexpr int64_t bound = int64_t{1} << 47;
    // Avoid subtracting unbounded ideal time; elapsed is at most 2^33.
    if (ideal >= elapsed + bound || ideal <= elapsed - bound) return std::nullopt;
    return CalculateASERT(*initial, policy.spacing, elapsed, distance,
        UintToArith256(policy.pow_limit), policy.half_life).GetCompact();
}

struct OrdinaryReward {
    profundus::Reward split;
    profundus::Amount cumulative_ordinary;
};

// A caller-supplied candidate schedule provides the subsidy, not fees.
// Reuse the existing 5% split and ordinary cap. Overshoot is refused;
// a final partial subsidy must be explicitly supplied by the schedule.
// Cumulative issuance is NOT the UTXO balance; it must be authenticated
// by native chainstate accounting before this can become consensus.
inline constexpr std::optional<OrdinaryReward> OrdinarySubsidy(
    int height, profundus::Amount issued, profundus::Amount scheduled_subsidy)
{
    if (height < RANDOMX_ACTIVATION_HEIGHT) return std::nullopt;
    const auto split = profundus::SplitSubsidy(issued, scheduled_subsidy);
    if (!split) return std::nullopt;
    const auto next = xnuva::amount::CheckedAdd(
        issued, scheduled_subsidy, profundus::ORDINARY_CAP);
    if (!next) return std::nullopt;
    return OrdinaryReward{*split, *next};
}
static_assert(!profundus::MAINNET_ACTIVATION);
} // namespace numoneta::candidate
#endif
