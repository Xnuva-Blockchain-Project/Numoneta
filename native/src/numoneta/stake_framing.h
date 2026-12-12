// SPDX-License-Identifier: MIT
#pragma once
#include <primitives/block.h>
#include <serialize.h>

// Candidate framing adapted from Uminta founding_proof_type.h and block.h.
// Deliberately separate from CBlock: historical version-bit collision and
// native P2P/disk/compact-block compatibility must be proven before adoption.
namespace numoneta::candidate {
inline constexpr uint32_t STAKE_VERSION_BIT=uint32_t{1}<<26;
inline constexpr size_t PROTECTED_STAKE_WITNESS_BYTES=5366;
inline constexpr bool DeclaresStake(int32_t version)
{
    return (static_cast<uint32_t>(version)&STAKE_VERSION_BIT)!=0;
}
struct StakeEnvelope {
    CBlock block;
    std::string signature;
    SERIALIZE_METHODS(StakeEnvelope,obj)
    {
        READWRITE(obj.block);
        if (!DeclaresStake(obj.block.nVersion))
            throw std::ios_base::failure("missing candidate stake proof marker");
        READWRITE(LIMITED_STRING(obj.signature,PROTECTED_STAKE_WITNESS_BYTES));
        if (obj.signature.empty() || obj.signature.size()>PROTECTED_STAKE_WITNESS_BYTES)
            throw std::ios_base::failure("invalid candidate stake signature length");
    }
};
} // namespace numoneta::candidate
