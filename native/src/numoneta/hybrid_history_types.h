// SPDX-License-Identifier: MIT
#pragma once
#include <arith_uint256.h>
#include <consensus/amount.h>
#include <uint256.h>
#include <cstdint>

namespace numoneta::candidate {
struct ProofLane {
    uint64_t count{0};
    uint32_t prior_time{0},last_time{0},last_bits{0};
    uint256 last_block{};
    bool operator==(const ProofLane&) const = default;
};
struct HybridHistory {
    uint256 block{},work_anchor{},modifier{};
    int height{-1};
    arith_uint256 proven_work{};
    ProofLane work{},stake{};
    CAmount ordinary_issued{0};
    bool operator==(const HybridHistory&) const = default;
};

} // namespace numoneta::candidate
