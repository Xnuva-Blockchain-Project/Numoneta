// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/stake_kernel.h>
#include <numoneta/hybrid_history_types.h>
#include <numoneta/hybrid_record.h>
#include <numoneta/stake_framing.h>
#include <numoneta/stake_accounting.h>
#include <numoneta/native_restitution.h>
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

// Shared producer/RPC parent lookup. At first revival construct only the
// same canonical historical anchor that ConnectBlock will stage.
inline std::optional<HybridRecord> RestitutionParentRecord(
    const CBlockIndex& parent,const CCoinsViewCache& view,const Consensus::Params& params)
{
    if (!IsNumonetaForward(int64_t{parent.nHeight}+1,params) ||
        !parent.IsValid(BLOCK_VALID_SCRIPTS) ||
        view.GetBestBlock()!=parent.GetBlockHash()) return {};
    if (parent.nHeight==historical::TIP_HEIGHT) {
        auto history=HistoricalProofAnchor(parent,profundus::HISTORICAL);
        if (!history || !params.numoneta_six_phase_emission) return {};
        history->issued_categories=EmissionCeilings{};
        history->restitution=RestitutionLedger{};
        return HybridRecord{3,uint256{},*history};
    }
    auto record=view.GetHybridAt(parent.GetBlockHash());
    if (!record || record->format!=3 || !record->WellFormed() ||
        record->history.height!=parent.nHeight || record->history.block!=parent.GetBlockHash() ||
        record->history.proven_work!=parent.nChainWork) return {};
    return record;
}

// Caller must supply a fully authenticated proof and checked reward claim.
// Never call on unverified headers or use this as a proof validity test.
inline std::optional<HybridHistory> AdvanceVerifiedHistory(
    const HybridHistory& parent,const CBlockHeader& header,
    uint32_t authenticated_bits,const std::optional<COutPoint>& kernel,
    CAmount verified_ordinary_issued,
    std::optional<std::pair<CAmount,CAmount>> category_claim=std::nullopt)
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
    if (next.restitution) {
        next.restitution->claims.clear();
        next.restitution->prior_claim.SetNull();
    }
    if (parent.issued_categories) {
        if (!category_claim) return {};
        const auto [pub,dev]=*category_claim;
        if (!ForwardClaimWithinCeilings(next.height-historical::TIP_HEIGHT,stake,
                *parent.issued_categories,pub,dev) ||
            verified_ordinary_issued-parent.ordinary_issued!=pub+dev) return {};
        auto& c=*next.issued_categories;
        if (stake) c.stake+=pub; else c.work+=pub;
        c.development+=dev;
    } else if (category_claim) return {};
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

// For a real forward profile, derive actual gross issuance from the
// designated reward transaction, excluding returned principal and fees.
inline std::optional<OrdinaryReward> ActualProofReward(int height,
    const Consensus::Params& params,const HybridRecord& parent,const CBlock& block,
    CAmount fees,const CScript& recipient)
{
    const auto scheduled=ForwardReward(height,params);
    if (!scheduled || !params.numoneta_six_phase_emission) return scheduled;
    if (parent.format<2 || !parent.WellFormed() || parent.history.height!=height-1 ||
        fees<0 || fees>profundus::CAP || block.vtx.empty()) return {};
    const bool stake=DeclaresStake(block.nVersion);
    const size_t reward_index=stake?1:0,dev_index=stake?3:1;
    if (block.vtx.size()<=reward_index || !block.vtx[reward_index]) return {};
    const auto restitution=ParseRestitutionCoinbase(block,height,params);
    if (!restitution) return {};
    const auto& tx=stake?*block.vtx[reward_index]:*restitution->ordinary;
    if (stake && (tx.vout.size()<3 || tx.vout.size()>4)) return {};
    CAmount pub=0,dev=0;
    for (size_t i=stake?2:0;i<tx.vout.size();++i) {
        const auto& out=tx.vout[i];
        if (i==dev_index && out.scriptPubKey==recipient) {
            if (out.nValue<0 || out.nValue>profundus::CAP) return {};
            dev=out.nValue;
        } else {
            const auto sum=xnuva::amount::CheckedAdd(pub,out.nValue,profundus::CAP);
            if (!sum) return {};
            pub=*sum;
        }
    }
    const auto claimed=pub-std::min(pub,fees);
    const auto count=int64_t{height}-historical::TIP_HEIGHT;
    if (!ForwardClaimWithinCeilings(count,stake,*parent.history.issued_categories,claimed,dev)) return {};
    return OrdinaryReward{{claimed,dev},scheduled->cumulative_ordinary};
}

inline std::optional<OrdinaryReward> MaximumProofReward(int height,
    const Consensus::Params& params,const HybridHistory& parent,bool stake)
{
    const auto scheduled=ForwardReward(height,params);
    if (!scheduled || !params.numoneta_six_phase_emission) return scheduled;
    if (!parent.issued_categories || parent.height!=height-1) return {};
    const auto gross=MaxForwardProofClaim(int64_t{height}-historical::TIP_HEIGHT,stake,
        *parent.issued_categories);
    if (!gross) return {};
    return OrdinaryReward{{*gross-*gross/20,*gross/20},scheduled->cumulative_ordinary};
}

// Reconstruct output provenance from an already authenticated transition and
// its native undo. This is NOT admission of an unverified block, nor is a
// matching record alone proof of a detached signature. The caller must retain
// the native indexed-block authentication gate.
inline std::optional<std::vector<std::vector<CAmount>>> ReconstructHybridEligibility(
    const CBlock& block, const CBlockUndo& undo, const HybridRecord& previous,
    const HybridRecord& current, const OrdinaryReward& reward, const CScript& recipient,
    const Consensus::Params* params=nullptr,const CCoinsViewCache* view=nullptr)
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
    std::optional<RestitutionPlan> restitution;
    if (previous.format==3) {
        if (!params || !view) return {};
        restitution=ParseRestitutionCoinbase(block,current.history.height,*params);
        if (!restitution) return {};
    }
    std::optional<COutPoint> kernel;
    std::vector<std::vector<CAmount>> result(block.vtx.size());
    CAmount issued = 0;
    std::optional<std::pair<CAmount,CAmount>> category_claim;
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
        if (previous.format>=2) category_claim=std::pair{claim->public_subsidy,claim->development_subsidy};
        result[0].assign(block.vtx[0]->vout.size(), 0);
        result[1] = claim->eligibility;
    } else {
        if (!block.stake_signature.empty()) return {};
        const auto& ordinary=restitution?*restitution->ordinary:*block.vtx[0];
        const auto claim = AccountMiningClaim(ordinary, reward, recipient, *fees);
        const auto eligibility = MiningRewardEligibility(ordinary, reward, recipient, *fees);
        if (!claim || !eligibility) return {};
        const auto total = AccumulateMiningIssuance(previous.history.ordinary_issued, *claim, reward);
        if (!total) return {};
        issued = *total;
        if (previous.format>=2) category_claim=std::pair{claim->public_subsidy,claim->development_subsidy};
        result[0] = *eligibility;
    }
    for (size_t i = stake ? 2 : 1; i < block.vtx.size(); ++i) {
        const auto eligibility = TransferEligibility(*block.vtx[i], undo.vtxundo[i-1].vprevout);
        if (!eligibility) return {};
        result[i] = *eligibility;
    }
    auto reconstructed = AdvanceVerifiedHistory(previous.history, block, block.nBits, kernel, issued,category_claim);
    if (!reconstructed || (restitution && !ApplyRestitution(*reconstructed,previous,*restitution,*view,*params)) ||
        *reconstructed != current.history) return {};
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
