// SPDX-License-Identifier: MIT
#pragma once
#include <wallet/db.h>
#include <wallet_keys.hpp>
#include <consensus/amount.h>
#include <primitives/transaction.h>
#include <primitives/block.h>
#include <uint256.h>

class CCoinsViewCache;
class ChainstateManager;
namespace wallet { class CWallet; }
#include <ios>
#include <utility>

namespace profundus::wallet_native {
// Staged native record format; no creation or receiving API yet.
inline const std::string RECORD_KEY{"numoneta-protected-record-v1"};
struct Record {
    std::uint32_t version{1};
    tx::Digest chain{},commitment{};
    std::array<unsigned char,48> wrapped{};
    wallet::Envelope encrypted{};
    template<typename Stream> void Serialize(Stream& s) const {
        s << version << chain << commitment << wrapped << encrypted;
    }
    template<typename Stream> void Unserialize(Stream& s) {
        s >> version >> chain >> commitment >> wrapped >> encrypted;
        if(version!=1 || !s.empty()) throw std::ios_base::failure("invalid native protected record");
    }
};
// Structural startup validation never claims cryptographic ownership.
[[nodiscard]] bool ValidateRecord(::wallet::DatabaseBatch& batch,bool flagged) noexcept;
// Read-only availability gate. A configured chain alone does not enable
// custody: the immutable wallet format must also be supported.
[[nodiscard]] bool CustodyAvailable(ChainstateManager& manager) noexcept;
// Structural discovery only; not a balance or proof of ownership.
[[nodiscard]] std::optional<CScript> TrackedScript(::wallet::CWallet& owner) noexcept;
// Caller must hold cs_wallet and establish complete rescan coverage.
[[nodiscard]] bool MarkCoverage(::wallet::CWallet& owner,const uint256& scanned_tip) noexcept;
}

namespace profundus::wallet_lab {
// Disposable database adapter only. Never write to a real wallet.dat. This record is deliberately outside production wallet loading,
// feature flags, address generation and migration. No KDF or key source
// is selected here; the caller supplies a dedicated authenticated key.
using RecordKey = std::pair<std::string,std::pair<tx::Digest,tx::Digest>>;
[[nodiscard]] RecordKey Key(const tx::Digest& chain,const tx::Digest& commitment);
struct Record {
    std::uint32_t version{1};
    wallet::Envelope encrypted{};
    template<typename Stream> void Serialize(Stream& s) const {
        s << version << encrypted;
    }
    template<typename Stream> void Unserialize(Stream& s) {
        s >> version >> encrypted;
        if(version!=1 || !s.empty()) throw std::ios_base::failure("invalid lab envelope record");
    }
};
// Caller owns the transaction, rollback on false, and database isolation.
// Verify ownership before writing; never overwrite or commit here.
[[nodiscard]] bool Store(::wallet::DatabaseBatch& batch,const tx::Digest& chain,
    const tx::Digest& commitment,tx::Bytes wrapping_key,const wallet::Envelope& encrypted) noexcept;
// Structural read only; callers must not infer ownership from existence.
[[nodiscard]] std::optional<Record> ReadEncrypted(::wallet::DatabaseBatch& batch,
    const tx::Digest& chain,const tx::Digest& commitment) noexcept;
[[nodiscard]] std::optional<wallet::PublicPair> Recover(::wallet::DatabaseBatch& batch,
    const tx::Digest& chain,const tx::Digest& commitment,tx::Bytes wrapping_key) noexcept;
// No retained unlock state; an empty/mismatched key fails closed.
// Signing a candidate digest is not approval, funding or broadcasting.
[[nodiscard]] std::optional<std::vector<std::uint8_t>> Sign(::wallet::DatabaseBatch& batch,
    const tx::Digest& chain,const tx::Digest& commitment,const tx::Digest& spending,
    tx::Bytes wrapping_key) noexcept;

// Laboratory approval snapshot, not a wallet unlock or authenticated user
// approval token. The caller must hold the relevant view/wallet locks and
// explicitly approve the preview and fee cap. No production key custody.
// Initial scope: all inputs belong to the same protected record; no
// coinbase, partial signing, legacy inputs, PSBT, or broadcasting.
struct SpendPreview {
    tx::Digest chain,commitment,transaction_digest;
    uint256 tip;
    int spend_height;
    CAmount fee;
    validation::LabEncoding encoding;
    bool operator==(const SpendPreview&) const = default;
};
[[nodiscard]] std::optional<SpendPreview> PreviewSpend(
    const CTransaction& unsigned_tx,const CCoinsViewCache& coins,
    const uint256& genesis,int spend_height,const tx::Digest& commitment,
    validation::LabEncoding encoding,bool allow_mature_forward_coinbase=false) noexcept;
// Recompute from the current authenticated view. Never return a partially
// signed transaction; keep the caller's unsigned transaction unchanged.
// Approval covers all inputs/outputs, amounts, scripts, sequences, locktime,
// version, chain and tip. Native script/locktime policy and activation still
// require independent validation; this is not a production spend API.
[[nodiscard]] std::optional<CMutableTransaction> SignApprovedSpend(
    ::wallet::DatabaseBatch& batch,const CTransaction& unsigned_tx,
    const CCoinsViewCache& coins,const uint256& genesis,int spend_height,
    const SpendPreview& approved,CAmount max_fee,tx::Bytes wrapping_key) noexcept;

}

namespace profundus::wallet_native {
// Native entry points remain unavailable while CustodyAvailable is false.
// All operations bind the active chain and return no result on refusal.
[[nodiscard]] std::optional<wallet::PublicPair> GetProtectedRecord(
    ChainstateManager& manager,::wallet::CWallet& owner,bool create) noexcept;
[[nodiscard]] std::optional<CMutableTransaction> BuildProtectedPayment(
    ChainstateManager& manager,::wallet::CWallet& owner,
    const std::vector<COutPoint>& points,const CScript& destination,
    CAmount amount,CAmount fee) noexcept;
[[nodiscard]] std::optional<wallet_lab::SpendPreview> PreviewSpend(
    ChainstateManager& manager,::wallet::CWallet& owner,const CTransaction& transaction) noexcept;
[[nodiscard]] std::optional<CMutableTransaction> SignSpend(
    ChainstateManager& manager,::wallet::CWallet& owner,const CTransaction& transaction,
    const uint256& approved_tip,const tx::Digest& approved_digest,CAmount max_fee) noexcept;
}

namespace profundus::wallet_native {
struct ProtectedBalance {
    uint256 tip;
    CAmount available_verified{}, confirmed_reserved{}, confirmed_coinbase_held{}, pending_incoming{};
    std::size_t absent_or_unrelated{};
};
struct TrackedInventory {
    ProtectedBalance balance;
    size_t tracked_outputs{};
    bool full_rescan_covered{false};
    std::vector<std::pair<COutPoint,CAmount>> spendable;
    std::vector<COutPoint> eligible;
    CAmount eligible_amount{0}; // Subset of available funds, not additional balance.
};
// Construct and validate one current-slot candidate; never submit or alter balances.
[[nodiscard]] std::optional<CBlock> BuildStakeCandidate(
    ChainstateManager& manager,::wallet::CWallet& owner,const COutPoint& point) noexcept;
[[nodiscard]] std::optional<TrackedInventory> InspectTracked(
    ChainstateManager& manager,::wallet::CWallet& owner) noexcept;
}
