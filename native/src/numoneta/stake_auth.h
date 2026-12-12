// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/stake_kernel.h>
#include <consensus/merkle.h>
#include <hash.h>
#include <pubkey.h>
#include <script/interpreter.h>

namespace numoneta::candidate {
// Detached candidate proof only. Historical block serialization unchanged.
inline CScript StakeMarker(const CBlockHeader& header,int height)
{
    const std::vector<unsigned char> domain{'N','U','M','T','-','S','T','A','K','E','-','V','1'};
    return CScript()<<OP_RETURN<<domain
        <<std::vector<unsigned char>(header.hashPrevBlock.begin(),header.hashPrevBlock.end())
        <<int64_t{height}<<int64_t{header.nTime}<<int64_t{header.nBits};
}
inline uint256 StakeHeaderDigest(const uint256& genesis,const CBlockHeader& header)
{
    return (HashWriter{}<<std::string{"NUMT-STAKE-HEADER-V1"}<<genesis<<header.GetHash()).GetHash();
}
inline bool CheckClassicalStakeAuthorization(const CBlock& block,const Coin& principal,
    const COutPoint& expected_point,int height,const uint256& genesis,
    std::span<const unsigned char> detached_signature)
{
    const auto expected_genesis=uint256::FromHex("00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538");
    if (!expected_genesis || genesis!=*expected_genesis ||
        height<RANDOMX_ACTIVATION_HEIGHT || principal.IsSpent() ||
        !principal.ValidStakeEligibility() || principal.stake_eligible<=0 ||
        block.vtx.size()<2 || detached_signature.empty() || detached_signature.size()>72) return false;
    for (const auto& tx:block.vtx) if (!tx) return false;
    bool mutated=false;
    if (BlockMerkleRoot(block,&mutated)!=block.hashMerkleRoot || mutated) return false;
    const auto& stake=*block.vtx[1];
    if (!block.vtx[0]->IsCoinBase() || stake.IsCoinBase() ||
        stake.vin.size()!=1 || stake.vin[0].prevout!=expected_point ||
        stake.vout.size()<3 || stake.vout[0].nValue!=0 ||
        stake.vout[0].scriptPubKey!=StakeMarker(block,height) ||
        stake.vout[1]!=principal.out) return false;
    // Exact compressed P2PK only. Protected scripts cannot fall back to
    // this path; their hybrid authorization adapter remains outstanding.
    const auto& script=principal.out.scriptPubKey;
    auto it=script.begin();
    opcodetype opcode;
    std::vector<unsigned char> bytes;
    if (script.size()!=35 || !script.GetOp(it,opcode,bytes) || opcode!=33 ||
        bytes.size()!=33 || !script.GetOp(it,opcode) ||
        opcode!=OP_CHECKSIG || it!=script.end()) return false;
    const CPubKey key(bytes);
    if (!key.IsFullyValid() || !key.IsCompressed()) return false;
    const auto& input=stake.vin[0];
    auto sig_it=input.scriptSig.begin();
    std::vector<unsigned char> signature;
    if (!input.scriptSig.GetOp(sig_it,opcode,signature) ||
        sig_it!=input.scriptSig.end() || signature.empty() ||
        signature.back()!=SIGHASH_ALL || !input.scriptWitness.IsNull()) return false;
    if (!VerifyScript(input.scriptSig,script,&input.scriptWitness,
        SCRIPT_VERIFY_DERSIG|SCRIPT_VERIFY_STRICTENC|SCRIPT_VERIFY_LOW_S,
        TransactionSignatureChecker(&stake,0,principal.out.nValue,MissingDataBehavior::FAIL))) return false;
    return key.Verify(StakeHeaderDigest(genesis,block),
        std::vector<unsigned char>(detached_signature.begin(),detached_signature.end()));
}
} // namespace numoneta::candidate
