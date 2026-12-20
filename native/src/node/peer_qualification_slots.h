// SPDX-License-Identifier: MIT
#ifndef BITCOIN_NODE_PEER_QUALIFICATION_SLOTS_H
#define BITCOIN_NODE_PEER_QUALIFICATION_SLOTS_H

#include <algorithm>
#include <optional>

namespace node {
// An explicit, isolated manual-peer qualification mode may reuse otherwise
// reserved automatic outbound slots. Disabled by default; production and
// automatic-address-manager operation retain the existing allocation.
constexpr std::optional<int> QualificationInboundSlots(bool enabled,
    bool use_addrman_outgoing, int automatic_connections, int manual_outbound)
{
    if (!enabled || use_addrman_outgoing) return std::nullopt;
    return std::max(0, automatic_connections - manual_outbound);
}
} // namespace node

#endif // BITCOIN_NODE_PEER_QUALIFICATION_SLOTS_H
