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
    }
    bool WellFormed() const
    {
        const auto& h=history;
        if (format!=1 || h.height<historical::TIP_HEIGHT ||
            h.block.IsNull() || h.work_anchor.IsNull() || h.proven_work==0 ||
            h.ordinary_issued<profundus::HISTORICAL ||
            h.ordinary_issued>profundus::ORDINARY_CAP) return false;
        const uint64_t distance=uint64_t(h.height-historical::TIP_HEIGHT);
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
        if (!WellFormed() || !prev.WellFormed() || parent!=prev.history.block ||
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
        if (advanced(a.work,b.work) && unchanged(a.stake,b.stake)) {
            const auto credit=GetBitsProof(b.work.last_bits);
            return credit!=0 && b.proven_work>a.proven_work &&
                b.proven_work==a.proven_work+credit && b.work_anchor==b.block;
        }
        return advanced(a.stake,b.stake) && unchanged(a.work,b.work) &&
            b.proven_work==a.proven_work && b.work_anchor==a.work_anchor;
    }
};
} // namespace numoneta::candidate
