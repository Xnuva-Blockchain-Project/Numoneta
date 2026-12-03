// SPDX-License-Identifier: MIT
#pragma once
#include <chain.h>
#include <numoneta/forward_policy.h>
#include <xnuva/pow_validation.h>
#include <xnuva/randomx_context.h>

namespace numoneta::candidate {
// Explicit laboratory choice of the existing shared activation-relative
// seed algorithm. Not an approved production seed schedule. No fallback.
struct HeaderPolicy {
    Difficulty difficulty;
    int activation_relative_epoch;
};

struct HeaderContext {
    uint32_t bits;
    xnuva::RandomXSeed seed;
};

// Only previously validated native indices may be supplied. This is a
// branch-local context resolver, not authentication of arbitrary indices.
inline std::optional<HeaderContext> ResolveForwardHeader(
    const CBlockIndex* parent, const HeaderPolicy& policy)
{
    if (!parent || !parent->phashBlock ||
        parent->nHeight < historical::TIP_HEIGHT ||
        parent->nHeight == std::numeric_limits<int>::max() ||
        policy.activation_relative_epoch <= 0) return std::nullopt;
    constexpr uint256 boundary_hash{historical::TIP};
    const auto* boundary = parent->GetAncestor(historical::TIP_HEIGHT);
    if (!boundary || !boundary->phashBlock ||
        boundary->GetBlockHash() != boundary_hash) return std::nullopt;
    const int height = parent->nHeight + 1;
    std::optional<uint32_t> anchor_time;
    if (height > RANDOMX_ACTIVATION_HEIGHT) {
        const auto* anchor = parent->GetAncestor(RANDOMX_ACTIVATION_HEIGHT);
        if (!anchor || !anchor->phashBlock ||
            anchor->nBits != policy.difficulty.initial_bits) return std::nullopt;
        anchor_time = anchor->nTime;
    }
    const auto bits = NextBits(height, parent->nTime, anchor_time, policy.difficulty);
    if (!bits) return std::nullopt;
    const auto seed_height = xnuva::consensus_pow::RandomXSeedHeight(
        height, RANDOMX_ACTIVATION_HEIGHT, policy.activation_relative_epoch);
    if (!seed_height || *seed_height > parent->nHeight) return std::nullopt;
    const auto* seed = parent->GetAncestor(static_cast<int>(*seed_height));
    if (!seed || !seed->phashBlock) return std::nullopt;
    return HeaderContext{*bits, {static_cast<int>(*seed_height), seed->GetBlockHash()}};
}

// Isolated forward header proof candidate. Not called by live header or
// block acceptance. No production activation, chainstate or timestamp rules.
inline xnuva::PoWValidationResult CheckForwardHeader(
    const CBlockHeader& header, const CBlockIndex* parent,
    const Consensus::Params& historical_params, const HeaderPolicy& policy,
    xnuva::RandomXLightContextCache& contexts)
{
    using R = xnuva::PoWValidationResult;
    if (!historical_params.numoneta_historical ||
        historical_params.hashGenesisBlock != uint256{historical::GENESIS})
        return R::CONTEXT_UNAVAILABLE;
    const auto context = ResolveForwardHeader(parent, policy);
    if (!context) return R::CONTEXT_UNAVAILABLE;
    if (header.hashPrevBlock != parent->GetBlockHash() ||
        header.nBits != context->bits) return R::INVALID;
    auto forward_params = historical_params;
    forward_params.powLimit = policy.difficulty.pow_limit;
    return xnuva::ValidateRandomXProofOfWork(header, context->seed,
        forward_params, contexts);
}
static_assert(!profundus::MAINNET_ACTIVATION);
} // namespace numoneta::candidate
