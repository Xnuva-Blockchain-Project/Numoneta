#ifndef XNUVA_CHAIN_IDENTITY_GUARD_H
#define XNUVA_CHAIN_IDENTITY_GUARD_H

#include <arith_uint256.h>
#include <chain.h>
#include <common/args.h>
#include <net.h>
#include <net_processing.h>
#include <node/context.h>
#include <sync.h>
#include <uint256.h>
#include <validation.h>
#include <xnuva/chain_identity_security.h>
#include <numoneta/historical.hpp>
#include <numoneta/hybrid_history.h>
#include <util/signalinterrupt.h>

#include <stdexcept>
#include <vector>

namespace xnuva::security {

// A temporary production-readiness loss, not a consensus or identity failure.
// The CPU producer may retry only this explicitly classified condition.
class MiningReadinessUnavailable : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/**
 * Verify the immutable Xnuva mainnet chain identity while cs_main is held.
 *
 * This is deliberately independent of RPC, miner scripts, wallets and P2P
 * state so it can be called from the central BlockAssembler path. Test chains
 * are unaffected.
 */
inline void EnforceMainnetChainIdentityLocked(ChainstateManager& chainman)
{
    if (chainman.GetParams().IsTestChain()) return;

    static_assert(HasQualifiedChainIdentity());
    AssertLockHeld(::cs_main);

    if (chainman.GetConsensus().numoneta_historical) {
        // Replace donor fingerprints with Numoneta's authenticated boundary.
        // Preserve all immutable chain, authenticated tip and runtime guards.
        if (!chainman.GetConsensus().numoneta_forward)
            throw std::runtime_error("NUMONETA MINING SAFETY: revival disabled");
        const CChain& chain = chainman.ActiveChain();
        const auto* genesis = chain[0];
        const auto* boundary = chain[numoneta::historical::TIP_HEIGHT];
        const auto* tip = chain.Tip();
        if (!genesis || !boundary || !tip ||
            genesis->GetBlockHash() != uint256{numoneta::historical::GENESIS} ||
            boundary->GetBlockHash() != uint256{numoneta::historical::TIP} ||
            boundary->nChainWork != UintToArith256(uint256{"00000000000000000000000000000000000000000000000000048f2b9dfa1d51"}) ||
            tip->nChainWork < boundary->nChainWork)
            throw std::runtime_error("NUMONETA MINING SAFETY: historical identity or chainwork mismatch");
        const auto& params=chainman.GetConsensus();
        const auto& coins=chainman.ActiveChainstate().CoinsTip();
        if (!tip->IsValid(BLOCK_VALID_SCRIPTS) ||
            coins.GetBestBlock()!=tip->GetBlockHash() ||
            tip->nHeight==std::numeric_limits<int>::max() ||
            !params.NumonetaShieldActive(tip->nHeight+1) ||
            !numoneta::candidate::ForwardReward(tip->nHeight+1,params))
            throw std::runtime_error("NUMONETA MINING SAFETY: incomplete authenticated forward profile");
        if (tip!=boundary && !numoneta::candidate::CompareStoredHybrid(coins,*tip,*tip))
            throw std::runtime_error("NUMONETA MINING SAFETY: authenticated hybrid history unavailable");
        // A header arriving between readiness sampling and template assembly
        // is temporary; refuse production until the native tip catches up.
        // Check all immutable identity and authenticated history invariants first.
        if (tip!=chainman.m_best_header)
            throw MiningReadinessUnavailable("NUMONETA MINING SAFETY: active tip is not the best header");
        return;
    }
    const uint256 expected_block1{MAINNET_BLOCK1};
    const uint256 expected_anchor{MAINNET_BURIED_ANCHOR};
    const uint256 minimum_chainwork_blob{MAINNET_MINIMUM_CHAINWORK};
    const arith_uint256 minimum_chainwork{UintToArith256(minimum_chainwork_blob)};

    const CChain& active_chain{chainman.ActiveChain()};
    const CBlockIndex* tip{active_chain.Tip()};

    if (tip == nullptr) {
        throw std::runtime_error("XNUVA MINING SAFETY: active chain has no tip; block production refused");
    }

    if (active_chain.Height() < MAINNET_BURIED_ANCHOR_HEIGHT) {
        throw std::runtime_error("XNUVA MINING SAFETY: canonical anchor height 88 has not been reached; block production refused");
    }

    const CBlockIndex* block1{active_chain[1]};
    if (block1 == nullptr || block1->GetBlockHash() != expected_block1) {
        throw std::runtime_error("XNUVA MINING SAFETY: canonical block-1 fingerprint mismatch; block production refused");
    }

    const CBlockIndex* anchor{active_chain[MAINNET_BURIED_ANCHOR_HEIGHT]};
    if (anchor == nullptr || anchor->GetBlockHash() != expected_anchor) {
        throw std::runtime_error("XNUVA MINING SAFETY: canonical height-88 anchor mismatch; block production refused");
    }

    if (tip->nChainWork < minimum_chainwork) {
        throw std::runtime_error("XNUVA MINING SAFETY: active chainwork is below the qualified minimum; block production refused");
    }
}

/**
 * Verify chain identity with its own cs_main lock. This is useful from mining
 * interfaces that do not already hold the chain lock.
 */
inline void EnforceMainnetChainIdentity(ChainstateManager& chainman)
{
    if (chainman.GetParams().IsTestChain()) return;
    LOCK(::cs_main);
    EnforceMainnetChainIdentityLocked(chainman);
}

// One local production exception, confined to the first revival parent.
// No IBD latch or consensus/peer-validation rule is modified.
inline bool NumonetaRevivalBoundaryLocked(ChainstateManager& chainman)
{
    AssertLockHeld(::cs_main);
    const auto* tip=chainman.ActiveChain().Tip();
    return chainman.GetConsensus().numoneta_historical && tip && tip->phashBlock &&
        tip->nHeight==numoneta::historical::TIP_HEIGHT &&
        tip->GetBlockHash()==uint256{numoneta::historical::TIP};
}

inline bool NumonetaRevivalBootstrapReadyLocked(node::NodeContext& node, ChainstateManager& chainman)
{
    AssertLockHeld(::cs_main);
    if (!NumonetaRevivalBoundaryLocked(chainman) || !node.args ||
        !node.args->GetBoolArg("-enablemainnetmining",false) ||
        !node.args->GetBoolArg("-recoverstalemainnettip",false) ||
        node.exit_status.load()!=EXIT_SUCCESS ||
        (node.shutdown_signal && *node.shutdown_signal) || chainman.m_interrupt ||
        chainman.m_blockman.LoadingBlocks() || !node.connman ||
        !node.connman->GetNetworkActive() || !node.peerman) return false;
    try { EnforceMainnetChainIdentityLocked(chainman); }
    catch (const std::runtime_error&) { return false; }
    return node.peerman->HasNumonetaBoundaryPeer();
}

inline bool NumonetaRevivalBootstrapReady(node::NodeContext& node, ChainstateManager& chainman)
{
    LOCK(::cs_main);
    return NumonetaRevivalBootstrapReadyLocked(node,chainman);
}

/**
 * Full production guard for the local mining/template interfaces.
 *
 * In addition to the immutable chain identity, mainnet production requires the
 * node to be synchronised, P2P networking to be active, and at least one peer
 * to be connected. Test chains remain unaffected.
 */
inline void EnforceMainnetBlockProductionGuard(node::NodeContext& node, ChainstateManager& chainman)
{
    if (chainman.GetParams().IsTestChain()) return;

    static_assert(HasQualifiedChainIdentity());

    {
        LOCK(::cs_main);
        if (NumonetaRevivalBoundaryLocked(chainman)) {
            if (!NumonetaRevivalBootstrapReadyLocked(node,chainman))
                throw std::runtime_error("NUMONETA MINING SAFETY: first revival requires explicit recovery permission and a corroborating outbound boundary header");
            return;
        }
    }
    if (chainman.IsInitialBlockDownload()) {
        throw std::runtime_error("XNUVA MINING SAFETY: node is still synchronising; block production refused");
    }

    if (!node.connman || !node.connman->GetNetworkActive()) {
        throw std::runtime_error("XNUVA MINING SAFETY: P2P networking is inactive; block production refused");
    }

    std::vector<CNodeStats> peer_stats;
    node.connman->GetNodeStats(peer_stats);
    if (peer_stats.empty()) {
        throw std::runtime_error("XNUVA MINING SAFETY: no peer connections; block production refused");
    }

    EnforceMainnetChainIdentity(chainman);
}

} // namespace xnuva::security

#endif // XNUVA_CHAIN_IDENTITY_GUARD_H
