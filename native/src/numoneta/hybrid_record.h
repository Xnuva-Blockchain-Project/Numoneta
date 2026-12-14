// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/hybrid_history_types.h>
#include <chain.h>
#include <numoneta/historical.hpp>
#include <numoneta/policy.hpp>
#include <limits>
#include <serialize.h>

namespace numoneta::candidate {
// Versioned storage contract. Not yet registered in the live coin database.
// Store alongside the native UTXO batch, never in an independent side DB.
struct HybridRecord {
    uint32_t format{1};
    uint256 parent{};
    HybridHistory history{};
    bool operator==(const HybridRecord&) const = default;
    SERIALIZE_METHODS(HybridRecord,obj)
    {
        uint256 work;
        SER_WRITE(obj,work=ArithToUint256(obj.history.proven_work));
        READWRITE(obj.format,obj.parent,obj.history.block,obj.history.work_anchor,
            obj.history.modifier,obj.history.height,work,obj.history.ordinary_issued,
            obj.history.work.count,obj.history.work.prior_time,obj.history.work.last_time,
            obj.history.work.last_bits,obj.history.work.last_block,
            obj.history.stake.count,obj.history.stake.prior_time,obj.history.stake.last_time,
            obj.history.stake.last_bits,obj.history.stake.last_block);
        SER_READ(obj,obj.history.proven_work=UintToArith256(work));
        if (obj.format==2 || obj.format==3) {
            EmissionCeilings amounts;
            SER_WRITE(obj, amounts=obj.history.issued_categories.value());
            READWRITE(amounts.work,amounts.stake,amounts.development);
            SER_READ(obj, obj.history.issued_categories=amounts);
        } else if (obj.format==1) {
            SER_READ(obj,obj.history.issued_categories.reset());
        } else throw std::ios_base::failure("invalid NUMT hybrid record format");
        if (obj.format==3) {
            RestitutionLedger ledger;
            SER_WRITE(obj,ledger=obj.history.restitution.value());
            READWRITE(ledger.issued,ledger.last_claim,ledger.prior_claim,ledger.claims);
            SER_READ(obj,obj.history.restitution=std::move(ledger));
        } else {
            SER_READ(obj,obj.history.restitution.reset());
        }
    }
    bool WellFormed() const
    {
        const auto& h=history;
        if ((format<1 || format>3) || (format>=2)!=h.issued_categories.has_value() ||
            (format==3)!=h.restitution.has_value() || h.height<historical::TIP_HEIGHT ||
            h.block.IsNull() || h.work_anchor.IsNull() || h.proven_work==0 ||
            h.ordinary_issued<profundus::HISTORICAL ||
            h.ordinary_issued>profundus::ORDINARY_CAP) return false;
        const uint64_t distance=uint64_t(h.height-historical::TIP_HEIGHT);
        if (h.issued_categories) {
            const auto& c=*h.issued_categories;
            const auto cap=ForwardCategoryCeilings(distance);
            if (!cap || c.work<0 || c.stake<0 || c.development<0 ||
                c.work>cap->work || c.stake>cap->stake || c.development>cap->development ||
                c.work+c.stake+c.development!=h.ordinary_issued-profundus::HISTORICAL) return false;
        }
        if (h.restitution) {
            const auto& r=*h.restitution;
            if (r.issued<0 || r.issued>profundus::RESERVE ||
                (r.issued==0)!=r.last_claim.IsNull()) return false;
            CAmount delta=0;
            for (const auto& [id,amount]:r.claims) {
                if (id.IsNull() || amount<=0 || amount>r.issued-delta) return false;
                delta+=amount;
            }
            if (r.claims.empty()) {
                if (!r.prior_claim.IsNull() || r.last_claim==h.block) return false;
            } else if (r.last_claim!=h.block || r.prior_claim==h.block ||
                       (r.prior_claim.IsNull() && delta!=r.issued)) return false;
            if (!distance && r.issued!=0) return false;
        }
        const auto lane_valid=[](const ProofLane& lane) {
            if (!lane.count) return lane.last_block.IsNull() && !lane.prior_time &&
                !lane.last_time && !lane.last_bits;
            return !lane.last_block.IsNull() && lane.last_time && lane.last_bits &&
                (lane.count==1 ? lane.prior_time==0 : lane.prior_time!=0);
        };
        if (!lane_valid(h.work) || !lane_valid(h.stake) ||
            h.work.count>distance || h.stake.count!=distance-h.work.count) return false;
        if (!distance) return parent.IsNull() && h.block==uint256{historical::TIP} && h.work_anchor==h.block &&
            h.ordinary_issued==profundus::HISTORICAL;
        return !parent.IsNull() && parent!=h.block && h.work.count>0 &&
            h.work_anchor==h.work.last_block &&
            (h.block==h.work.last_block || h.block==h.stake.last_block);
    }
    bool Follows(const HybridRecord& prev) const
    {
        if (!WellFormed() || !prev.WellFormed() || format!=prev.format || parent!=prev.history.block ||
            int64_t(history.height)!=int64_t(prev.history.height)+1 ||
            history.ordinary_issued<prev.history.ordinary_issued) return false;
        const auto& a=prev.history;
        const auto& b=history;
        const auto unchanged=[](const ProofLane& x,const ProofLane& y) {
            return x.count==y.count && x.prior_time==y.prior_time &&
                x.last_time==y.last_time && x.last_bits==y.last_bits &&
                x.last_block==y.last_block;
        };
        const auto advanced=[&](const ProofLane& x,const ProofLane& y) {
            return x.count<std::numeric_limits<uint64_t>::max() && y.count==x.count+1 &&
                y.prior_time==x.last_time && y.last_block==b.block;
        };
        const bool work=advanced(a.work,b.work) && unchanged(a.stake,b.stake);
        const bool stake=advanced(a.stake,b.stake) && unchanged(a.work,b.work);
        if (!work && !stake) return false;
        if (a.issued_categories) {
            const auto& old=*a.issued_categories;
            const auto& next=*b.issued_categories;
            if ((work && next.stake!=old.stake) || (stake && next.work!=old.work) ||
                !ForwardClaimWithinCeilings(b.height-historical::TIP_HEIGHT,stake,old,
                    stake?next.stake-old.stake:next.work-old.work,next.development-old.development)) return false;
        }
        if (a.restitution) {
            const auto& old=*a.restitution;
            const auto& next=*b.restitution;
            if (next.claims.empty()) {
                if (next.issued!=old.issued || next.last_claim!=old.last_claim) return false;
            } else {
                if (!work || next.prior_claim!=old.last_claim) return false;
                CAmount delta=0;
                for (const auto& [id,amount]:next.claims) {
                    if (amount>profundus::RESERVE-old.issued-delta || old.claims.contains(id)) return false;
                    delta+=amount;
                }
                if (next.issued!=old.issued+delta) return false;
            }
        }
        if (work) {
            const auto credit=GetBitsProof(b.work.last_bits);
            return credit!=0 && b.proven_work>a.proven_work &&
                b.proven_work==a.proven_work+credit && b.work_anchor==b.block;
        }
        return stake &&
            b.proven_work==a.proven_work && b.work_anchor==a.work_anchor;
    }
};
} // namespace numoneta::candidate
