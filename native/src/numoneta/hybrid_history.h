// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/stake_kernel.h>
#include <numoneta/hybrid_history_types.h>
#include <numoneta/hybrid_record.h>
#include <numoneta/stake_framing.h>
#include <numoneta/stake_accounting.h>
#include <consensus/merkle.h>
#include <limits>

namespace numoneta::candidate {
// In-memory candidate history only. Native durable storage, branch undo and
// verified proof admission must be integrated together before use in fork choice.
inline std::optional<HybridHistory> HistoricalProofAnchor(const CBlockIndex& parent,
    CAmount authenticated_ordinary_issued)
{
    const auto expected=uint256::FromHex("00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538");
    if (!expected || !parent.phashBlock || parent.nHeight!=historical::TIP_HEIGHT ||
        !parent.IsValid(BLOCK_VALID_SCRIPTS) || parent.nChainWork==0 ||
        authenticated_ordinary_issued!=profundus::HISTORICAL) return {};
    const auto* genesis=parent.GetAncestor(0);
    if (!genesis || genesis->GetBlockHash()!=*expected ||
        parent.GetBlockHash()!=uint256{historical::TIP}) return {};
    // The exact historical tip must be authenticated by the caller using
    // the canonical historical checkpoint before constructing this anchor.
    HybridHistory result;
    result.block=parent.GetBlockHash();
    result.work_anchor=result.block;
    result.modifier=NextStakeModifier(result.block,*expected);
    result.height=parent.nHeight;
    result.proven_work=parent.nChainWork;
    result.ordinary_issued=authenticated_ordinary_issued;
    return result;
}

// Caller must supply a fully authenticated proof and checked reward claim.
// Never call on unverified headers or use this as a proof validity test.
inline std::optional<HybridHistory> AdvanceVerifiedHistory(
    const HybridHistory& parent,const CBlockHeader& header,
    uint32_t authenticated_bits,const std::optional<COutPoint>& kernel,
    CAmount verified_ordinary_issued)
{
    if (parent.height<historical::TIP_HEIGHT ||
        parent.height==std::numeric_limits<int>::max() ||
        parent.block.IsNull() || parent.work_anchor.IsNull() || parent.proven_work==0 ||
        header.hashPrevBlock!=parent.block || !header.nTime ||
        header.nBits!=authenticated_bits ||
        parent.ordinary_issued<profundus::HISTORICAL ||
        verified_ordinary_issued<parent.ordinary_issued ||
        verified_ordinary_issued>profundus::ORDINARY_CAP) return {};
    const bool stake=DeclaresStake(header.nVersion);
    if (stake!=kernel.has_value() || (kernel && kernel->IsNull()) ||
        (stake && parent.height==historical::TIP_HEIGHT)) return {};
    HybridHistory next=parent;
    next.block=header.GetHash();
    ++next.height;
    next.ordinary_issued=verified_ordinary_issued;
    auto& lane=stake?next.stake:next.work;
    if (lane.count==std::numeric_limits<uint64_t>::max()) return {};
    ++lane.count;
    lane.prior_time=lane.last_time;
    lane.last_time=header.nTime;
    lane.last_bits=header.nBits;
    lane.last_block=next.block;
    if (!stake) {
        const auto credit=GetBitsProof(header.nBits);
        const auto total=parent.proven_work+credit;
        if (credit==0 || total<=parent.proven_work) return {};
        next.proven_work=total;
        next.work_anchor=next.block;
    }
    next.modifier=NextStakeModifier(kernel?kernel->hash.ToUint256():next.block,parent.modifier);
    return next;
}

// Reconstruct output provenance from an already authenticated transition and
// its native undo. This is NOT admission of an unverified block, nor is a
// matching record alone proof of a detached signature. The caller must retain
// the native indexed-block authentication gate.
inline std::optional<std::vector<std::vector<CAmount>>> ReconstructHybridEligibility(
    const CBlock& block, const CBlockUndo& undo, const HybridRecord& previous,
    const HybridRecord& current, const OrdinaryReward& reward, const CScript& recipient)
{
    if (!current.Follows(previous) || current.history.block != block.GetHash() ||
        block.hashPrevBlock != previous.history.block || block.vtx.empty() ||
        undo.vtxundo.size() != block.vtx.size() - 1) return {};
    for (const auto& tx : block.vtx) if (!tx) return {};
    if (!block.vtx[0]->IsCoinBase()) return {};
    bool mutated = false;
    if (BlockMerkleRoot(block, &mutated) != block.hashMerkleRoot || mutated) return {};
    const bool stake = DeclaresStake(block.nVersion);
    const auto fees = FeesFromUndo(block, undo, stake ? 2 : 1);
    if (!fees) return {};
    std::optional<COutPoint> kernel;
    std::vector<std::vector<CAmount>> result(block.vtx.size());
    CAmount issued = 0;
    if (stake) {
        if (block.vtx.size() < 2 || block.stake_signature.empty() ||
            block.stake_signature.size() > PROTECTED_STAKE_WITNESS_BYTES ||
            block.vtx[1]->vin.size() != 1 || undo.vtxundo[0].vprevout.size() != 1) return {};
        for (const auto& out : block.vtx[0]->vout) if (out.nValue != 0) return {};
        const auto claim = AccountStakeClaim(*block.vtx[1], undo.vtxundo[0].vprevout[0],
            reward, recipient, previous.history.ordinary_issued, *fees);
        if (!claim) return {};
        kernel = block.vtx[1]->vin[0].prevout;
        issued = claim->ordinary_issued;
        result[0].assign(block.vtx[0]->vout.size(), 0);
        result[1] = claim->eligibility;
    } else {
        if (!block.stake_signature.empty()) return {};
        const auto claim = AccountMiningClaim(*block.vtx[0], reward, recipient, *fees);
        const auto eligibility = MiningRewardEligibility(*block.vtx[0], reward, recipient, *fees);
        if (!claim || !eligibility) return {};
        const auto total = AccumulateMiningIssuance(previous.history.ordinary_issued, *claim, reward);
        if (!total) return {};
        issued = *total;
        result[0] = *eligibility;
    }
    for (size_t i = stake ? 2 : 1; i < block.vtx.size(); ++i) {
        const auto eligibility = TransferEligibility(*block.vtx[i], undo.vtxundo[i-1].vprevout);
        if (!eligibility) return {};
        result[i] = *eligibility;
    }
    const auto reconstructed = AdvanceVerifiedHistory(previous.history, block, block.nBits, kernel, issued);
    if (!reconstructed || *reconstructed != current.history) return {};
    return result;
}

// Uminta's deterministic ordering, for independently authenticated records
// on this same historical anchor only. No production fork-choice call site.
inline int CompareVerifiedHistory(const HybridHistory& a,const HybridHistory& b)
{
    if (a.proven_work!=b.proven_work) return a.proven_work>b.proven_work?1:-1;
    if (a.work_anchor!=b.work_anchor) return b.work_anchor<a.work_anchor?1:-1;
    if (a.height!=b.height) return a.height>b.height?1:-1;
    if (a.block!=b.block) return b.block<a.block?1:-1;
    return 0;
}
// Compare only exact, fully validated native records; never use header
// work as a substitute for authenticated hybrid history.
inline std::optional<int> CompareStoredHybrid(const CCoinsViewCache& view,
    const CBlockIndex& a,const CBlockIndex& b)
{
    const auto read=[&](const CBlockIndex& index)->std::optional<HybridRecord> {
        if (!index.phashBlock || !index.IsValid(BLOCK_VALID_SCRIPTS) ||
            index.nHeight<historical::TIP_HEIGHT) return {};
        const auto* anchor=index.GetAncestor(historical::TIP_HEIGHT);
        if (!anchor || anchor->GetBlockHash()!=uint256{historical::TIP}) return {};
        const auto record=view.GetHybridAt(index.GetBlockHash());
        if (!record || !record->WellFormed() ||
            record->history.block!=index.GetBlockHash() ||
            record->history.height!=index.nHeight ||
            record->history.proven_work!=index.nChainWork) return {};
        if (index.nHeight>historical::TIP_HEIGHT) {
            if (!index.pprev || record->parent!=index.pprev->GetBlockHash()) return {};
            const auto prev=view.GetHybridAt(record->parent);
            if (!prev || !record->Follows(*prev)) return {};
            const auto& lane=DeclaresStake(index.nVersion)?record->history.stake:record->history.work;
            if (lane.last_block!=record->history.block || lane.last_bits!=index.nBits ||
                lane.last_time!=index.nTime) return {};
        }
        return record;
    };
    const auto left=read(a),right=read(b);
    if (!left || !right) return {};
    return CompareVerifiedHistory(left->history,right->history);
}
} // namespace numoneta::candidate
