// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chain.h>
#include <chain/ancestry.h>
#include <numoneta/proof_type.h>
#include <numoneta/historical.hpp>
#include <consensus/pow/target_work.h>
#include <tinyformat.h>
#include <util/check.h>

std::string CBlockIndex::ToString() const
{
    return strprintf("CBlockIndex(pprev=%p, nHeight=%d, merkle=%s, hashBlock=%s)",
                     pprev, nHeight, hashMerkleRoot.ToString(), GetBlockHash().ToString());
}

void CChain::SetTip(CBlockIndex& block)
{
    CBlockIndex* pindex = &block;
    vChain.resize(pindex->nHeight + 1);
    while (pindex && vChain[pindex->nHeight] != pindex) {
        vChain[pindex->nHeight] = pindex;
        pindex = pindex->pprev;
    }
}

std::vector<uint256> LocatorEntries(const CBlockIndex* index)
{
    return xnuva::chain::LocatorEntries<uint256>(index,
        [](const CBlockIndex& block) { return block.GetBlockHash(); });
}

CBlockLocator GetLocator(const CBlockIndex* index)
{
    return CBlockLocator{LocatorEntries(index)};
}

const CBlockIndex *CChain::FindFork(const CBlockIndex *pindex) const {
    if (pindex == nullptr) {
        return nullptr;
    }
    if (pindex->nHeight > Height())
        pindex = pindex->GetAncestor(Height());
    while (pindex && !Contains(pindex))
        pindex = pindex->pprev;
    return pindex;
}

CBlockIndex* CChain::FindEarliestAtLeast(int64_t nTime, int height) const
{
    std::pair<int64_t, int> blockparams = std::make_pair(nTime, height);
    std::vector<CBlockIndex*>::const_iterator lower = std::lower_bound(vChain.begin(), vChain.end(), blockparams,
        [](CBlockIndex* pBlock, const std::pair<int64_t, int>& blockparams) -> bool { return pBlock->GetBlockTimeMax() < blockparams.first || pBlock->nHeight < blockparams.second; });
    return (lower == vChain.end() ? nullptr : *lower);
}

const CBlockIndex* CBlockIndex::GetAncestor(int height) const
{
    return xnuva::chain::GetAncestor(this, height);
}

CBlockIndex* CBlockIndex::GetAncestor(int height)
{
    return const_cast<CBlockIndex*>(static_cast<const CBlockIndex*>(this)->GetAncestor(height));
}

void CBlockIndex::BuildSkip()
{
    if (pprev)
        pskip = pprev->GetAncestor(xnuva::chain::GetSkipHeight(nHeight));
}

bool IsNumonetaForward(int64_t height,const Consensus::Params& params)
{
    static const uint256 genesis{"00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538"};
    return params.numoneta_historical && params.numoneta_forward &&
        params.hashGenesisBlock==genesis && height>numoneta::historical::TIP_HEIGHT;
}
bool IsForwardStake(int32_t version, int64_t height, const Consensus::Params& params)
{
    return IsNumonetaForward(height,params) && numoneta::candidate::DeclaresStake(version);
}
void BuildNumonetaWorkHistory(CBlockIndex& index,const Consensus::Params& params)
{
    if (!IsNumonetaForward(index.nHeight,params) || !index.pprev) return;
    const auto& parent=*index.pprev;
    const bool stake=IsForwardStake(index.nVersion,index.nHeight,params);
    index.numoneta_work_count=parent.numoneta_work_count+(!stake);
    index.numoneta_last_work=stake?parent.numoneta_last_work:&index;
    index.numoneta_has_stake=parent.numoneta_has_stake || stake;
    index.numoneta_asert_anchor=parent.numoneta_asert_anchor;
    if (!stake && !index.numoneta_asert_anchor) index.numoneta_asert_anchor=&index;
    // Transition from the 120-second bootstrap to the selected work lane
    // at the first stake. Anchor on the previous actual work, not stake time.
    if (stake && !parent.numoneta_has_stake) index.numoneta_asert_anchor=parent.numoneta_last_work;
}

arith_uint256 GetBitsProof(uint32_t bits)
{
    return xnuva::consensus_pow::WorkForCompact<arith_uint256>(bits);
}

int64_t GetBlockProofEquivalentTime(const CBlockIndex& to, const CBlockIndex& from, const CBlockIndex& tip, const Consensus::Params& params)
{
    arith_uint256 r;
    int sign = 1;
    if (to.nChainWork > from.nChainWork) {
        r = to.nChainWork - from.nChainWork;
    } else {
        r = from.nChainWork - to.nChainWork;
        sign = -1;
    }
    // Reuse Uminta's proof-aware equivalent-time calculation. A stake
    // block must not be used as the work-rate denominator. Keep historical
    // Numoneta entries on the original work path.
    const CBlockIndex* work_tip = LastWorkIndex(&tip, params);
    if (!work_tip || GetBitsProof(work_tip->nBits) == 0) {
        return sign * std::numeric_limits<int64_t>::max();
    }
    const bool forward_work = params.numoneta_historical && params.numoneta_forward &&
        work_tip->nHeight > numoneta::historical::TIP_HEIGHT &&
        params.hashGenesisBlock == uint256{"00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538"};
    const int64_t spacing = forward_work ?
        (tip.numoneta_has_stake ? params.numoneta_work_lane_spacing : params.numoneta_forward_spacing)
        : params.nPowTargetSpacing;
    if (spacing <= 0) return sign * std::numeric_limits<int64_t>::max();
    r = r * arith_uint256(spacing) / GetBitsProof(work_tip->nBits);
    if (r.bits() > 63) {
        return sign * std::numeric_limits<int64_t>::max();
    }
    return sign * int64_t(r.GetLow64());
}

/** Find the last common ancestor two blocks have.
 *  Both pa and pb must be non-nullptr. */
const CBlockIndex* LastCommonAncestor(const CBlockIndex* pa, const CBlockIndex* pb) {
    return xnuva::chain::LastCommonAncestor(pa, pb,
        [](bool condition) { Assume(condition); });
}
