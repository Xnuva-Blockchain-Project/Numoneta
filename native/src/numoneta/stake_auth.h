// SPDX-License-Identifier: MIT
#pragma once
#include <numoneta/stake_kernel.h>
#include <consensus/merkle.h>
#include <hash.h>
#include <pubkey.h>
#include <script/interpreter.h>
#ifdef NUMONETA_NATIVE_SHIELD
#include <node/profundus_adapter.h>
#include <consensus/validation.h>
#include <memory>
#endif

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
// Candidate only: the caller must authenticate the parent view, kernel,
// expected target, and block-wide witness commitment before invoking this.
// Neither a valid signature nor this return value establishes block validity.
enum class StakeAuthorization { Valid, Invalid, LocalError };
#ifdef NUMONETA_NATIVE_SHIELD
inline StakeAuthorization CheckProtectedStakeAuthorization(
    const CBlock& block,const CCoinsViewCache& parent_view,
    const COutPoint& expected_point,int height,const Consensus::Params& params,
    std::span<const unsigned char> detached_signature)
{
    using S=StakeAuthorization;
    try {
        const auto genesis=uint256::FromHex("00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538");
        const auto budget=::profundus::core_adapter::NumonetaShieldBudget(params,height);
        if (!genesis || params.hashGenesisBlock!=*genesis || !budget) return S::LocalError;
        if (block.hashPrevBlock!=parent_view.GetBestBlock() ||
            block.vtx.size()<2 || detached_signature.size()!=::profundus::tx::WITNESS_BYTES) return S::Invalid;
        for (const auto& transaction:block.vtx) if (!transaction) return S::Invalid;
        bool mutated=false;
        if (BlockMerkleRoot(block,&mutated)!=block.hashMerkleRoot || mutated ||
            GetWitnessCommitmentIndex(block)==NO_WITNESS_COMMITMENT) return S::Invalid;
        const auto principal=parent_view.GetCoin(expected_point);
        if (!principal || principal->IsSpent()) return S::LocalError;
        const auto& script=principal->out.scriptPubKey;
        const auto& stake=*block.vtx[1];
        if (!principal->ValidStakeEligibility() || principal->stake_eligible<=0 ||
            script.size()!=34 || script[0]!=OP_2 || script[1]!=32 ||
            !block.vtx[0]->IsCoinBase() || stake.IsCoinBase() ||
            stake.vin.size()!=1 || stake.vin[0].prevout!=expected_point ||
            stake.vout.size()<3 || stake.vout[0].nValue!=0 ||
            stake.vout[0].scriptPubKey!=StakeMarker(block,height) ||
            stake.vout[1]!=principal->out || stake.vout[2].scriptPubKey!=script)
            return S::Invalid;
        const auto match=::profundus::tx::matches_output({script.data()+2,32},detached_signature);
        if (match==::profundus::tx::Result::operational_error) return S::LocalError;
        if (match!=::profundus::tx::Result::ok) return S::Invalid;
        const auto witness=::profundus::tx::parse_witness(detached_signature);
        if (!witness) return S::Invalid;
        std::unique_ptr<secp256k1_context,decltype(&secp256k1_context_destroy)>
            classical(secp256k1_context_create(SECP256K1_CONTEXT_NONE),secp256k1_context_destroy);
        ::profundus::pq::Provider provider;
        if (!classical || !provider.ready()) return S::LocalError;
        // Reserve the header authorization charge before checking the input.
        auto remaining=*budget;
        if (!::profundus::tx::charge(remaining.used,1,remaining.cost_per_protected_input,remaining.limit))
            return S::Invalid;
        const ::profundus::validation::VerificationTask task{StakeBytes(StakeHeaderDigest(*genesis,block)),*witness};
        const auto verified=::profundus::validation::verify_task(StakeBytes(*genesis),task,classical.get(),&provider);
        if (verified!=::profundus::validation::Result::protected_inputs_valid)
            return ::profundus::core_adapter::ClassifyCandidate(verified)==::profundus::core_adapter::CandidateDisposition::reject_candidate?
                S::Invalid:S::LocalError;
        const auto outcome=::profundus::core_adapter::CheckCandidate(stake,parent_view,*genesis,true,
            remaining,classical.get(),&provider,nullptr,::profundus::validation::LabEncoding::regtest_v2);
        if (outcome.result==::profundus::validation::Result::protected_inputs_valid) return S::Valid;
        return ::profundus::core_adapter::ClassifyCandidate(outcome.result)==::profundus::core_adapter::CandidateDisposition::reject_candidate?
            S::Invalid:S::LocalError;
    } catch (...) { return S::LocalError; }
}
#endif
} // namespace numoneta::candidate
