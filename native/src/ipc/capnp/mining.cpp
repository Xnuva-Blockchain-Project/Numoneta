// Copyright (c) 2024-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <consensus/amount.h>
#include <ipc/capnp/mining.capnp.h>
#include <ipc/capnp/mining-types.h>
#include <ipc/capnp/mining.capnp.proxy-types.h>

#include <mp/proxy-types.h>

// The generated IPC default must match the network's existing monetary limit,
// including builds with unit tests disabled. Do not change consensus to match IPC.
static_assert(ipc::capnp::messages::MAX_MONEY == MAX_MONEY,
              "IPC mining fee threshold must match consensus MAX_MONEY");

namespace mp {
} // namespace mp
