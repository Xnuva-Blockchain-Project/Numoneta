// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>

namespace numoneta::candidate {
inline constexpr uint32_t STAKE_VERSION_BIT=uint32_t{1}<<26;
inline constexpr size_t PROTECTED_STAKE_WITNESS_BYTES=5366;
inline constexpr bool DeclaresStake(int32_t version)
{
    return (static_cast<uint32_t>(version)&STAKE_VERSION_BIT)!=0;
}
} // namespace numoneta::candidate
