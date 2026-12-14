// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/eligibility_policy.h>
#include <numoneta/hybrid_record.h>
#include <hash.h>
#include <pubkey.h>
#include <algorithm>
#include <set>
#include <utility>

namespace numoneta::candidate {
// NUMT-only redemption format. A zero-value OP_RETURN marker followed by
// the exact manifest-authorized output. The authorization binds chain, the
// reconciled underlying right, amount and recipient; miners cannot redirect.
// Work coinbase placement keeps ordinary transaction and stake rules intact.
inline const std::vector<unsigned char> HRR_TAG{'N','U','M','T','-','H','R','R','-','V','1'};
inline uint256 RestitutionDigest(const uint256& genesis,const uint256& id,
    const Consensus::Params::NumonetaRestitutionEntry& entry)
{
    return (HashWriter{}<<std::string{"NUMT-HRR-REDEEM-V1"}<<genesis<<id
        <<entry.category<<entry.amount<<entry.recipient_script).GetHash();
}
struct RestitutionPlan {
    CTransactionRef ordinary;
    CAmount paid{0};
    std::vector<hrr::CandidateEntitlement> claims;
};
inline hrr::EntitlementId RestitutionId(const uint256& id)
{
    hrr::EntitlementId result{};
    std::copy(id.begin(),id.end(),result.begin());
    return result;
}
inline uint256 RestitutionHash(const hrr::EntitlementId& id)
{
    uint256 result;
    std::copy(id.begin(),id.end(),result.begin());
    return result;
}
inline bool RestitutionManifestValid(const Consensus::Params& params)
{
    CAmount total=0;
    for (const auto& [id,e]:params.numoneta_restitution_manifest) {
        const CScript destination(e.recipient_script.begin(),e.recipient_script.end());
        const CPubKey key(e.claimant_pubkey);
        if (id.IsNull() || e.category>1 || e.amount<=0 ||
            e.amount>profundus::RESERVE-total || destination.empty() ||
            destination.IsUnspendable() || destination.size()>MAX_SCRIPT_SIZE ||
            !key.IsCompressed() || !key.IsFullyValid()) return false;
        total+=e.amount;
    }
    return true;
}
inline std::optional<RestitutionPlan> ParseRestitutionCoinbase(
    const CBlock& block,int height,const Consensus::Params& params)
{
    if (block.vtx.empty() || !block.vtx[0] || !block.vtx[0]->IsCoinBase()) return {};
    RestitutionPlan plan{block.vtx[0]};
    std::optional<CMutableTransaction> ordinary;
    std::set<uint256> seen;
    const auto& outputs=block.vtx[0]->vout;
    for (size_t i=0;i<outputs.size();++i) {
        const auto& script=outputs[i].scriptPubKey;
        auto it=script.begin();
        opcodetype op;
        std::vector<unsigned char> tag,idbytes,signature;
        if (!script.GetOp(it,op) || op!=OP_RETURN ||
            !script.GetOp(it,op,tag) || tag!=HRR_TAG) continue;
        if (!params.numoneta_historical || !params.numoneta_forward ||
            height<=historical::TIP_HEIGHT || height<params.numoneta_restitution_height ||
            DeclaresStake(block.nVersion) || i<2 || i+1>=outputs.size() || outputs[i].nValue!=0 ||
            !script.GetOp(it,op,idbytes) || idbytes.size()!=32 ||
            !script.GetOp(it,op,signature) || signature.empty() || signature.size()>72 ||
            it!=script.end()) return {};
        uint256 id;
        std::copy(idbytes.begin(),idbytes.end(),id.begin());
        if (!seen.insert(id).second) return {};
        if (!ordinary && !RestitutionManifestValid(params)) return {};
        const auto e=params.numoneta_restitution_manifest.find(id);
        if (e==params.numoneta_restitution_manifest.end()) return {};
        const auto& entry=e->second;
        const CScript dest(entry.recipient_script.begin(),entry.recipient_script.end());
        const auto& payout=outputs[i+1];
        // No overlap with dev reward or witness commitment slots.
        if (payout.scriptPubKey!=dest || payout.nValue!=entry.amount ||
            entry.amount>profundus::RESERVE-plan.paid) return {};
        const CPubKey key(entry.claimant_pubkey);
        if (!key.Verify(RestitutionDigest(params.hashGenesisBlock,id,entry),signature)) return {};
        if (!ordinary) ordinary.emplace(*block.vtx[0]);
        // Preserve indices (and designated development output) for provenance.
        ordinary->vout[i]=CTxOut{0,CScript()<<OP_RETURN};
        ordinary->vout[i+1]=CTxOut{0,CScript()<<OP_RETURN};
        plan.paid+=entry.amount;
        plan.claims.push_back({RestitutionId(id),
            entry.category==0?hrr::Category::historical:hrr::Category::migration,entry.amount});
        ++i;
    }
    if (ordinary) plan.ordinary=MakeTransactionRef(std::move(*ordinary));
    return plan;
}

// Called only against the authenticated parent record, never an operator
// claim counter. Traverse claim-bearing records, not every intervening block.
// Reuse HRR's atomic reserve and cross-category duplicate check.
inline bool ApplyRestitution(HybridHistory& next,const HybridRecord& previous,
    const RestitutionPlan& plan,const CCoinsViewCache& view,
    const Consensus::Params& params)
{
    if (plan.claims.empty()) return plan.paid==0;
    if (previous.format!=3 || !previous.history.restitution || !next.restitution ||
        !previous.WellFormed() || !RestitutionManifestValid(params)) return false;
    const auto& prior=*previous.history.restitution;
    hrr::AccountingState before{{hrr::kReserve,previous.history.ordinary_issued,prior.issued},{}};
    auto cursor=prior.last_claim;
    CAmount left=prior.issued;
    int64_t height=int64_t{previous.history.height}+1;
    while (!cursor.IsNull()) {
        const auto rec=view.GetHybridAt(cursor);
        if (!rec || !rec->WellFormed() || rec->format!=3 ||
            rec->history.block!=cursor || rec->history.height>=height) return false;
        const auto& ledger=*rec->history.restitution;
        if (ledger.claims.empty() || ledger.last_claim!=cursor || ledger.issued!=left) return false;
        for (const auto& [id,amount]:ledger.claims) {
            const auto entry=params.numoneta_restitution_manifest.find(id);
            if (entry==params.numoneta_restitution_manifest.end() || entry->second.amount!=amount ||
                amount>left || !before.accounted.emplace(RestitutionId(id),amount).second) return false;
            left-=amount;
        }
        height=rec->history.height;
        cursor=ledger.prior_claim;
    }
    if (left!=0) return false;
    const auto after=hrr::PreviewAccounting(before,plan.claims);
    if (!after || after->totals.restitution_issued-prior.issued!=plan.paid) return false;
    auto& ledger=*next.restitution;
    ledger.issued=after->totals.restitution_issued;
    ledger.prior_claim=prior.last_claim;
    ledger.last_claim=next.block;
    for (const auto& item:plan.claims)
        if (!ledger.claims.emplace(RestitutionHash(item.underlying_id),item.exact_amount).second) return false;
    return true;
}
// The local producer and RPC use the exact consensus parser rather than a
// second signature or amount rule. No real coinbase or UTXO is created.
struct RestitutionCandidate {
    std::vector<CTxOut> outputs;
    RestitutionPlan plan;
};
inline std::optional<RestitutionCandidate> BuildRestitutionCandidate(
    const Consensus::Params& params,int height,const uint256& id,
    const std::vector<unsigned char>& signature,const HybridRecord& parent,
    const CCoinsViewCache& view)
{
    const auto entry=params.numoneta_restitution_manifest.find(id);
    if (entry==params.numoneta_restitution_manifest.end() ||
        signature.empty() || signature.size()>72 ||
        !parent.WellFormed() || parent.history.height!=height-1 ||
        view.GetBestBlock()!=parent.history.block) return {};
    const auto& item=entry->second;
    const CScript destination(item.recipient_script.begin(),item.recipient_script.end());
    std::vector<CTxOut> outputs{
        CTxOut{0,CScript()<<OP_RETURN<<HRR_TAG<<std::vector<unsigned char>(id.begin(),id.end())<<signature},
        CTxOut{item.amount,destination}};
    CMutableTransaction cb;
    cb.vin.resize(1);
    cb.vin[0].prevout.SetNull();
    cb.vin[0].scriptSig=CScript()<<height<<OP_0;
    cb.vout={CTxOut{0,CScript()<<OP_RETURN},CTxOut{0,CScript()<<OP_RETURN}};
    cb.vout.insert(cb.vout.end(),outputs.begin(),outputs.end());
    CBlock fixture;
    fixture.nVersion=1;
    fixture.vtx.push_back(MakeTransactionRef(std::move(cb)));
    auto plan=ParseRestitutionCoinbase(fixture,height,params);
    if (!plan || plan->claims.size()!=1) return {};
    auto scratch=parent.history;
    if (!scratch.restitution) return {};
    scratch.restitution->claims.clear();
    // Only the predicate is used here; no synthetic history is persisted.
    if (!ApplyRestitution(scratch,parent,*plan,view,params)) return {};
    return RestitutionCandidate{std::move(outputs),std::move(*plan)};
}
} // namespace numoneta::candidate
