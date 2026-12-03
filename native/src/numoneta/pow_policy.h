// SPDX-License-Identifier: MIT
#ifndef NUMONETA_POW_POLICY_H
#define NUMONETA_POW_POLICY_H

#include <consensus/pow/transition.h>
#include <numoneta/historical.hpp>
#include <limits>

namespace numoneta {
inline constexpr int RANDOMX_ACTIVATION_HEIGHT = historical::TIP_HEIGHT + 1;
static_assert(RANDOMX_ACTIVATION_HEIGHT == 175169);

// Algorithm selection only. The epoch argument here satisfies the shared
// selector contract; it does not adopt a new seed derivation schedule.
inline constexpr int RANDOMX_EPOCH_CANDIDATE = 2048;
inline constexpr auto PlannedPoW(int height) noexcept
{
    return xnuva::consensus_pow::SelectPoWAlgorithm(
        height, RANDOMX_ACTIVATION_HEIGHT, RANDOMX_EPOCH_CANDIDATE,
        xnuva::consensus_pow::PoWAlgorithm::SHA256d);
}

// The historical-only replay executable must never accept revival blocks.
// Keep this independent of the planned algorithm and future activation policy.
inline constexpr bool HistoricalPoWAllowed(int height) noexcept
{
    return PlannedPoW(height) == xnuva::consensus_pow::PoWAlgorithm::SHA256d;
}
} // namespace numoneta

#endif
