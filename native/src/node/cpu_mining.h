// SPDX-License-Identifier: MIT
#ifndef NUMONETA_NODE_CPU_MINING_H
#define NUMONETA_NODE_CPU_MINING_H
#include <consensus/amount.h>
#include <cstdint>
#include <optional>
#include <memory>
#include <string>
class CScript;
namespace node {
struct NodeContext;
struct CpuMiningStatus {
    std::string state;
    std::string algorithm;
    std::uint64_t hashes{};
    std::uint64_t accepted{};
    std::uint64_t rejected{};
    std::uint64_t stale{};
    CAmount accepted_coinbase_value{};
    double hashes_per_second{};
    bool stopping{};
    bool finished{};
};
struct CpuMiningNetworkStatus {
    int height{};
    double difficulty{};
    CAmount next_subsidy{};
};
std::optional<CpuMiningNetworkStatus> GetCpuMiningNetworkStatus(NodeContext& node);
// Require the exact configured test chain or the Numoneta production safety gates.
bool CpuMiningReady(NodeContext& node);
// Local in-process CPU mining candidate. The owner must destroy it before
// node shutdown tears down chainstate. No wallet or RPC credentials retained.
class CpuMiningSession final {
public:
    CpuMiningSession(NodeContext& node, const CScript& reward, unsigned threads);
    ~CpuMiningSession();
    CpuMiningSession(const CpuMiningSession&) = delete;
    CpuMiningSession& operator=(const CpuMiningSession&) = delete;
    void requestStop();
    CpuMiningStatus status() const;
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
}
#endif
