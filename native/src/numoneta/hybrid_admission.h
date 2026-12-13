// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/stake_validation.h>
#include <numoneta/hybrid_history.h>
#include <numoneta/hybrid_record.h>
#include <numoneta/hybrid_difficulty.h>

namespace numoneta::candidate {
// Held full-proof composition interface. The host must authenticate scripts,
// undo and cumulative Shield authorization before calling.
// Work proof is supplied only by the native contextual RandomX verifier.
// Do not expose this interface to RPC, peer messages or header-only admission.
// Witness verification adapted from Uminta CheckFoundingWitness.
// Do not accept a commitment merely because its output is present.
inline bool CheckHybridWitness(const CBlock& block)
{
    if (block.vtx.empty() || !block.vtx[0] || !block.vtx[0]->IsCoinBase()) return false;
    for (const auto& tx:block.vtx) if (!tx) return false;
    const int index=GetWitnessCommitmentIndex(block);
    if (index==NO_WITNESS_COMMITMENT)
        return std::none_of(block.vtx.begin(),block.vtx.end(),[](const auto& tx){return tx->HasWitness();});
    const auto& stack=block.vtx[0]->vin[0].scriptWitness.stack;
    if (stack.size()!=1 || stack[0].size()!=32 || block.vtx[0]->vout[index].nValue!=0) return false;
    auto root=BlockWitnessMerkleRoot(block);
    CHash256().Write(root).Write(stack[0]).Finalize(root);
    return std::equal(root.begin(),root.end(),block.vtx[0]->vout[index].scriptPubKey.begin()+6);
}

// Count authorization resources from authenticated spent outputs, not from
// untrusted witness shape. Ordinary protected input signatures still require
// native provider validation. A protected stake header costs one extra unit.
inline bool CheckHybridShieldBudget(const CBlock& block,const CBlockUndo& undo,
    const Consensus::Params& params,int height)
{
#ifdef NUMONETA_NATIVE_SHIELD
    if (!params.NumonetaShieldActive(height)) return true;
    auto budget=::profundus::core_adapter::NumonetaShieldBudget(params,height);
    if (!budget) return false;
    if (undo.vtxundo.size()!=block.vtx.size()-1) return false;
    for (size_t i=0;i<undo.vtxundo.size();++i) {
        const auto& prev=undo.vtxundo[i].vprevout;
        if (prev.size()!=block.vtx[i+1]->vin.size()) return false;
        for (const auto& coin:prev) {
            if (coin.IsSpent()) return false;
            const auto& script=coin.out.scriptPubKey;
            if (script.size()!=34 || script[0]!=OP_2 || script[1]!=32) continue;
            if (!::profundus::tx::charge(budget->used,1,budget->cost_per_protected_input,budget->limit)) return false;
            if (i==0 && DeclaresStake(block.nVersion) &&
                !::profundus::tx::charge(budget->used,1,budget->cost_per_protected_input,budget->limit)) return false;
        }
    }
    return true;
#else
    return !params.NumonetaShieldActive(height);
#endif
}

// Only the native proof verifier may supply verified work or authenticated undo.
struct HybridAdmission {
    StakeAuthorization status{StakeAuthorization::LocalError};
    std::optional<HybridRecord> record;
    std::vector<CAmount> eligibility;
    size_t reward_index{0};
};

inline HybridAdmission ComposeVerifiedHybrid(
    const CBlock& block, std::span<const unsigned char> detached_signature,
    const Consensus::Params& params, const CBlockIndex& parent,
    const CCoinsViewCache& parent_view, const CBlockUndo& undo,
    const HybridRecord& parent_record, const StakeKernelPolicy& stake_policy,
    const HybridDifficulty& difficulty, bool native_work_verified)
{
    using S=StakeAuthorization;
    const auto invalid=[] {return HybridAdmission{S::Invalid,{},{},0};};
    try {
        if (!params.numoneta_historical || !params.numoneta_forward ||
            !parent.phashBlock || !parent.IsValid(BLOCK_VALID_SCRIPTS) ||
            parent.nHeight==std::numeric_limits<int>::max() ||
            parent.nHeight<historical::TIP_HEIGHT ||
            parent_view.GetBestBlock()!=parent.GetBlockHash() ||
            !parent_record.WellFormed() ||
            parent_record.history.block!=parent.GetBlockHash() ||
            parent_record.history.height!=parent.nHeight) return {};
        const auto saved=parent_view.GetHybridAt(parent.GetBlockHash());
        if (!saved || *saved!=parent_record) return {};
        const auto* boundary=parent.GetAncestor(historical::TIP_HEIGHT);
        if (!boundary || boundary->GetBlockHash()!=uint256{historical::TIP}) return {};
        if (difficulty.work_limit!=params.numoneta_forward_pow_limit || difficulty.stake_limit!=stake_policy.target_limit) return {};
        // Work follows the same native ASERT resolver as the producer and
        // contextual header validation; the damped rule is for stake only.
        const auto target=DeclaresStake(block.nVersion)
            ? NextHybridBits(difficulty,parent_record,true,stake_policy.minimum_eligible)
            : std::optional<uint32_t>{GetNextWorkRequired(&parent,&block,params)};
        if (!target || !*target) return {};
        const uint32_t expected_bits=*target;
        if (block.nBits!=expected_bits ||
            block.hashPrevBlock!=parent.GetBlockHash() ||
            block.GetBlockTime()<=parent.GetMedianTimePast() ||
            block.vtx.empty() || undo.vtxundo.size()!=block.vtx.size()-1)
            return invalid();
        for (const auto& tx:block.vtx) if (!tx) return invalid();
        bool mutated=false;
        if (BlockMerkleRoot(block,&mutated)!=block.hashMerkleRoot || mutated || !CheckHybridWitness(block) ||
            !CheckHybridShieldBudget(block,undo,params,parent.nHeight+1))
            return invalid();
        const auto recipient=DevelopmentScript(params);
        const bool stake=DeclaresStake(block.nVersion);
        const auto fees=FeesFromUndo(block,undo,stake?2:1);
        if (!recipient || !fees) return {};
        const auto restitution=ParseRestitutionCoinbase(block,parent.nHeight+1,params);
        const auto reward=ActualProofReward(parent.nHeight+1,params,parent_record,block,*fees,*recipient);
        if (!reward || !restitution) return invalid();
        std::optional<COutPoint> kernel;
        std::vector<CAmount> eligible;
        CAmount issued=0;
        std::optional<std::pair<CAmount,CAmount>> category_claim;
        if (stake) {
            if (native_work_verified || detached_signature.empty() ||
                detached_signature.size()>PROTECTED_STAKE_WITNESS_BYTES) return invalid();
            StakeEnvelope envelope{block,std::string(
                reinterpret_cast<const char*>(detached_signature.data()),detached_signature.size())};
            auto result=CheckStakeEnvelope(envelope,stake_policy,params,parent,parent_view,
                undo,parent_record.history.modifier,expected_bits,
                parent_record.history.ordinary_issued,*reward,*recipient);
            if (result.status!=S::Valid) return {result.status,{},{},0};
            if (!result.claim || !result.kernel) return {};
            kernel=result.kernel;
            issued=result.claim->ordinary_issued;
            if (parent_record.format>=2) category_claim=std::pair{result.claim->public_subsidy,result.claim->development_subsidy};
            eligible=std::move(result.claim->eligibility);
        } else {
            if (!detached_signature.empty()) return invalid();
            if (!native_work_verified) return {};
            const auto fees=FeesFromUndo(block,undo);
            if (!fees) return invalid();
            const auto claim=AccountMiningClaim(*restitution->ordinary,*reward,*recipient,*fees);
            auto values=MiningRewardEligibility(*restitution->ordinary,*reward,*recipient,*fees);
            if (!claim || !values) return invalid();
            const auto total=AccumulateMiningIssuance(parent_record.history.ordinary_issued,*claim,*reward);
            if (!total) return invalid();
            issued=*total;
            if (parent_record.format>=2) category_claim=std::pair{claim->public_subsidy,claim->development_subsidy};
            eligible=std::move(*values);
        }
        auto history=AdvanceVerifiedHistory(parent_record.history,block,
            expected_bits,kernel,issued,category_claim);
        if (!history || !ApplyRestitution(*history,parent_record,*restitution,parent_view,params)) return invalid();
        HybridRecord record{parent_record.format,parent.GetBlockHash(),*history};
        if (!record.Follows(parent_record)) return {};
        return {S::Valid,record,std::move(eligible),stake?size_t{1}:size_t{0}};
    } catch (...) {return {};}
}
} // namespace numoneta::candidate
