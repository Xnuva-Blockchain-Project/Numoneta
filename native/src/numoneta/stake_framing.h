// SPDX-License-Identifier: MIT
#pragma once
#include <primitives/block.h>
#include <serialize.h>

// Compatibility envelope for the staged adapter. Serialize the header and
// transactions directly so the detached proof is encoded exactly once.
namespace numoneta::candidate {
struct StakeEnvelope {
    CBlock block;
    std::string signature;
    SERIALIZE_METHODS(StakeEnvelope,obj)
    {
        READWRITE(AsBase<CBlockHeader>(obj.block), obj.block.vtx);
        if (!DeclaresStake(obj.block.nVersion))
            throw std::ios_base::failure("missing candidate stake proof marker");
        READWRITE(LIMITED_STRING(obj.signature,PROTECTED_STAKE_WITNESS_BYTES));
        if (obj.signature.empty() || obj.signature.size()>PROTECTED_STAKE_WITNESS_BYTES)
            throw std::ios_base::failure("invalid candidate stake signature length");
    }
};
} // namespace numoneta::candidate
