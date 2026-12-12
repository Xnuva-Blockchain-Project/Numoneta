// SPDX-License-Identifier: MIT
#pragma once
#include <validation.hpp>
#include <checkqueue.h>
#include <uint256.h>
#include <consensus/params.h>
class CTransaction;
class CCoinsView;
class TxValidationState;
class BlockValidationState;
namespace profundus::core_adapter {
// Isolated candidate queue: at most four chunks per transaction. This is
// a laboratory scheduling bound, not a consensus limit. Each chunk owns
// its cryptographic contexts for the duration of its work.
inline constexpr std::size_t MAX_CANDIDATE_CHUNKS=4;
// Disposable regtest fixture constants only, never mainnet parameters.
inline constexpr std::uint64_t REGTEST_PROTECTED_COST=5;
inline constexpr std::uint64_t REGTEST_PROTECTED_LIMIT=10;
// Production callers must supply an explicitly configured forward profile.
// Unlike laboratory fixtures, there is no fallback resource budget.
[[nodiscard]] inline std::optional<validation::WorkBudget> NumonetaShieldBudget(
    const Consensus::Params& params, int height) noexcept
{
    if (!params.NumonetaShieldActive(height)) return std::nullopt;
    return validation::WorkBudget{0, params.numoneta_shield.protected_cost,
        params.numoneta_shield.block_limit};
}
struct CandidateCheckJob {
    const tx::Digest* chain;
    std::span<const validation::VerificationTask> tasks;
    validation::Result* result;
    std::optional<int> operator()() const noexcept;
};
using CandidateQueue=CCheckQueue<CandidateCheckJob>;
// Development-only native core adapter. Deliberately not invoked by
// ConnectBlock, mempool, mining, RPC or production wallet operations.
// Caller must hold the relevant chainstate synchronization and supply the
// authenticated current coins view. The synthetic marker is NOT a witness
// version or a spendable production output. No whole-transaction validity.
// Optional caller-owned dedicated queue must outlive this synchronous call.
// Queued checks own their contexts; supplied context/provider are used only
// in the synchronous path. Workers never read the coins view.
[[nodiscard]] validation::Outcome CheckCandidate(
    const CTransaction& transaction, const CCoinsView& coins,
    const uint256& genesis, bool lab_active, validation::WorkBudget budget,
    const secp256k1_context* classical, const pq::Provider* provider,
    CandidateQueue* queue=nullptr, validation::LabEncoding encoding=validation::LabEncoding::synthetic) noexcept;

// Candidate-only disposition. Not a consensus validity decision. Inactive
// means the laboratory check is unavailable, not that an input is invalid.
enum class CandidateDisposition { continue_legacy, reject_candidate, defer_local };
[[nodiscard]] constexpr CandidateDisposition ClassifyCandidate(validation::Result result) noexcept {
    using R = validation::Result;
    using D = CandidateDisposition;
    switch (result) {
    case R::no_protected_inputs:
    case R::protected_inputs_valid: return D::continue_legacy;
    case R::malformed:
    case R::invalid_signature_or_key:
    case R::over_budget: return D::reject_candidate;
    case R::inactive:
    case R::local_error: return D::defer_local;
    }
    return D::defer_local;
}

// Transport actual candidate deferrals to native Error state. A rejection
// remains a candidate verdict, not native consensus-invalid: no production
// rules have been selected. Callers MUST branch on the returned disposition;
// IsValid() alone never proves candidate or legacy validity.
// A preexisting non-valid native state must not be overwritten.
[[nodiscard]] CandidateDisposition TransportCandidate(validation::Result result,
    TxValidationState& state);
[[nodiscard]] CandidateDisposition TransportCandidate(validation::Result result,
    BlockValidationState& state);

// Combine completed candidate results without order dependence. A local
// fault takes precedence over rejection until a retry can establish validity.
// Never pass individual failures into a first-error/short-circuit queue if
// this precedence is required. Work must already be bounded before dispatch.
[[nodiscard]] constexpr CandidateDisposition CombineCandidate(
    CandidateDisposition left, CandidateDisposition right) noexcept {
    using D = CandidateDisposition;
    const auto known = [](D d) {
        return d == D::continue_legacy || d == D::reject_candidate || d == D::defer_local;
    };
    if (!known(left) || !known(right) || left == D::defer_local || right == D::defer_local)
        return D::defer_local;
    if (left == D::reject_candidate || right == D::reject_candidate)
        return D::reject_candidate;
    return D::continue_legacy;
}

// Laboratory block-scoped session: serial caller, fresh instance per block
// attempt. Caller supplies the authenticated view at each non-coinbase
// transaction in block order (including earlier in-block effects). This
// session never updates coins, skips legacy validation, or establishes
// block validity. No consensus constants or live call sites.
class CandidateBlockSession {
    validation::WorkBudget m_budget;
    std::optional<validation::Result> m_terminal;
    validation::LabEncoding m_encoding;
public:
    CandidateBlockSession(std::uint64_t cost,std::uint64_t limit,
        validation::LabEncoding encoding=validation::LabEncoding::synthetic) noexcept
        : m_budget{0,cost,limit},m_encoding(encoding) {}
    CandidateBlockSession(const CandidateBlockSession&)=delete;
    CandidateBlockSession& operator=(const CandidateBlockSession&)=delete;
    [[nodiscard]] std::uint64_t Used() const noexcept { return m_budget.used; }
    [[nodiscard]] bool Stopped() const noexcept { return m_terminal.has_value(); }
    // A rejected/deferred attempt is terminal. Retry with a fresh session,
    // never refund and continue the partially evaluated block.
    [[nodiscard]] validation::Outcome CheckNext(
        const CTransaction& transaction,const CCoinsView& coins,
        const uint256& genesis,bool lab_active,const secp256k1_context* classical,
        const pq::Provider* provider,CandidateQueue* queue=nullptr) noexcept;
};
}
