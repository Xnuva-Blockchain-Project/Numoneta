// SPDX-License-Identifier: MIT
#pragma once
#include <arith_uint256.h>
#include <consensus/amount.h>
#include <uint256.h>
#include <cstdint>
#include <optional>
#include <map>
#include <numoneta/emission_policy.h>

namespace numoneta::candidate {
struct ProofLane {
    uint64_t count{0};
    uint32_t prior_time{0},last_time{0},last_bits{0};
    uint256 last_block{};
    bool operator==(const ProofLane&) const = default;
};
// Branch-local linked deltas: empty blocks carry only the total and last
// claim pointer, not a copy of every previous claim. A reorg selects the
// previous authenticated record, so redeemed rights are restored naturally.
struct RestitutionLedger {
    CAmount issued{0};
    uint256 last_claim{},prior_claim{};
    std::map<uint256,CAmount> claims;
    bool operator==(const RestitutionLedger&) const = default;
};
struct HybridHistory {
    uint256 block{},work_anchor{},modifier{};
    int height{-1};
    arith_uint256 proven_work{};
    ProofLane work{},stake{};
    CAmount ordinary_issued{0};
    std::optional<EmissionCeilings> issued_categories; // formats 2/3; forward issuance only
    std::optional<RestitutionLedger> restitution; // format 3
    bool operator==(const HybridHistory&) const = default;
};

} // namespace numoneta::candidate
