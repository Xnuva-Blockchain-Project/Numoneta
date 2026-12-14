// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/stake_auth.h>
#include <numoneta/stake_accounting.h>
#include <numoneta/stake_framing.h>
#include <consensus/validation.h>
#include <consensus/tx_check.h>
#include <consensus/consensus.h>
#include <limits>

namespace numoneta::candidate {
// Block-position-1 coinstake only. This is a narrow amount-check exception,
// not a transaction admission rule: full proof, fees, principal and subsidy
// MUST be authenticated by ComposeVerifiedHybrid before committing coins.
// Ordinary CheckTxInputs remains mandatory for mempool and all other txs.
inline bool CheckNativeCoinstakeInputs(const CTransaction& stake,
    const CCoinsViewCache& inputs,int height,CAmount amount_limit,
    const StakeKernelPolicy& policy,TxValidationState& state)
{
    const auto invalid=[&](const char* reason) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS,reason);
    };
    if (height<=RANDOMX_ACTIVATION_HEIGHT || stake.IsCoinBase() ||
        stake.vin.size()!=1 || stake.vout.size()<3 || stake.vout.size()>4 ||
        !policy.maturity_blocks || policy.minimum_eligible<=0)
        return invalid("numt-bad-coinstake-shape");
    const auto principal=inputs.GetCoin(stake.vin[0].prevout);
    if (!principal || principal->IsSpent() || !principal->ValidStakeEligibility() ||
        principal->nHeight<RANDOMX_ACTIVATION_HEIGHT ||
        int64_t{height}-principal->nHeight<policy.maturity_blocks ||
        principal->stake_eligible<policy.minimum_eligible ||
        principal->out.nValue<=0 || principal->out.nValue>amount_limit ||
        (principal->IsCoinBase() && !CoinbaseMature(true,principal->nHeight,height)))
        return invalid("numt-ineligible-coinstake-principal");
    if (stake.vout[0].nValue!=0 || !stake.vout[0].scriptPubKey.IsUnspendable() ||
        stake.vout[1]!=principal->out)
        return invalid("numt-coinstake-principal-mismatch");
    return CheckTransactionAmounts(stake,state,amount_limit);
}

// Isolated composition interface, not live consensus. The host must first
// authenticate ordinary transaction inputs, scripts and undo, full witness
// commitment, branch-local issuance/modifier/target and cumulative Shield
// resource accounting. No persistent history or fork choice is established.
struct StakeValidationResult {
    StakeAuthorization status{StakeAuthorization::LocalError};
    std::optional<StakeClaim> claim;
    std::optional<COutPoint> kernel;
};

inline StakeValidationResult CheckStakeEnvelope(
    const StakeEnvelope& envelope,const StakeKernelPolicy& policy,
    const Consensus::Params& params,const CBlockIndex& parent,
    const CCoinsViewCache& parent_view,const CBlockUndo& undo,
    const uint256& authenticated_modifier,uint32_t expected_bits,
    CAmount authenticated_parent_issued,const OrdinaryReward& scheduled_reward,
    const CScript& development_script)
{
    using S=StakeAuthorization;
    const auto invalid=[] {return StakeValidationResult{S::Invalid,{},{}};};
    try {
        const auto& block=envelope.block;
        if (!parent.phashBlock || parent.nHeight<RANDOMX_ACTIVATION_HEIGHT ||
            parent.nHeight==std::numeric_limits<int>::max() ||
            parent_view.GetBestBlock()!=parent.GetBlockHash()) return {};
        const int height=parent.nHeight+1;
        if (!DeclaresStake(block.nVersion) || block.hashPrevBlock!=parent.GetBlockHash() ||
            block.nBits!=expected_bits || block.vtx.size()<2 ||
            undo.vtxundo.size()!=block.vtx.size()-1) return invalid();
        for (const auto& tx:block.vtx) if (!tx) return invalid();
        const auto& cb=*block.vtx[0];
        const auto& stake=*block.vtx[1];
        if (!cb.IsCoinBase() || cb.vout.empty() || cb.vout.size()>2 ||
            cb.vout[0].nValue!=0 || !cb.vout[0].scriptPubKey.IsUnspendable() ||
            (cb.vout.size()==2 && (GetWitnessCommitmentIndex(block)!=1 ||
                cb.vout[1].nValue!=0)) || stake.IsCoinBase() ||
            stake.vin.size()!=1 || undo.vtxundo[0].vprevout.size()!=1)
            return invalid();
        const auto point=stake.vin[0].prevout;
        const auto principal=parent_view.GetCoin(point);
        if (!principal || principal->IsSpent()) return {};
        const auto& spent=undo.vtxundo[0].vprevout[0];
        if (spent.out!=principal->out || spent.nHeight!=principal->nHeight ||
            spent.fCoinBase!=principal->fCoinBase ||
            spent.stake_eligible!=principal->stake_eligible) return {};
        if (!CheckSelectiveKernel(policy,parent,parent_view,point,
            authenticated_modifier,block.nTime,expected_bits)) return invalid();
        CAmount fees=0;
        for (size_t i=2;i<block.vtx.size();++i) {
            const auto& tx=*block.vtx[i];
            const auto& prev=undo.vtxundo[i-1].vprevout;
            if (tx.IsCoinBase() || prev.size()!=tx.vin.size()) return invalid();
            CAmount inputs=0,outputs=0;
            for (size_t j=0;j<prev.size();++j) {
                if (tx.vin[j].prevout==point) return invalid();
                if (prev[j].IsSpent() || !prev[j].ValidStakeEligibility()) return {};
                if (!MoneyRange(prev[j].out.nValue)) return invalid();
                const auto sum=xnuva::amount::CheckedAdd(inputs,prev[j].out.nValue,profundus::CAP);
                if (!sum) return invalid();
                inputs=*sum;
            }
            for (const auto& out:tx.vout) {
                if (!MoneyRange(out.nValue)) return invalid();
                const auto sum=xnuva::amount::CheckedAdd(outputs,out.nValue,profundus::CAP);
                if (!sum) return invalid();
                outputs=*sum;
            }
            if (outputs>inputs) return invalid();
            const auto sum=xnuva::amount::CheckedAdd(fees,inputs-outputs,profundus::CAP);
            if (!sum) return invalid();
            fees=*sum;
        }
        const auto claim=AccountStakeClaim(stake,*principal,scheduled_reward,
            development_script,authenticated_parent_issued,fees);
        if (!claim) return invalid();
        const auto signature=std::span<const unsigned char>(
            reinterpret_cast<const unsigned char*>(envelope.signature.data()),envelope.signature.size());
        const auto& script=principal->out.scriptPubKey;
        if (script.size()==34 && script[0]==OP_2 && script[1]==32) {
#ifdef NUMONETA_NATIVE_SHIELD
            const auto auth=CheckProtectedStakeAuthorization(block,parent_view,point,height,params,signature);
            if (auth!=S::Valid) return {auth,{},{}};
#else
            return {};
#endif
        } else if (!CheckClassicalStakeAuthorization(block,*principal,point,height,
            params.hashGenesisBlock,signature)) return invalid();
        return {S::Valid,claim,point};
    } catch (...) {return {};}
}
} // namespace numoneta::candidate
