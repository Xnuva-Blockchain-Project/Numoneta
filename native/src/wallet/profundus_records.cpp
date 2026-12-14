// SPDX-License-Identifier: MIT
#include <wallet/profundus_records.h>
#include <wallet/wallet.h>
#include <wallet/crypter.h>
#include <wallet/walletdb.h>
#include <crypto/hmac_sha256.h>
#include <kernel/chainparams.h>
#include <validation.h>
#include <random.h>
#include <coins.h>
#include <consensus/tx_check.h>
#include <consensus/consensus.h>
#include <numoneta/historical.hpp>
#include <numoneta/hybrid_difficulty.h>
#include <numoneta/stake_auth.h>
#include <consensus/merkle.h>
#include <util/signalinterrupt.h>
#include <util/time.h>
#include <txmempool.h>
#include <script/interpreter.h>
#include <set>
#include <consensus/tx_verify.h>
#include <consensus/validation.h>
#include <algorithm>
#include <limits>
#include <policy/policy.h>
#include <interfaces/chain.h>

namespace profundus::wallet_native {
namespace {
tx::Digest Raw(const uint256& value)
{
    tx::Digest out{};
    std::copy(value.begin(),value.end(),out.begin());
    return out;
}

bool IsCandidateChain(const tx::Digest& chain)
{
    const auto expected = uint256::FromHex("00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538");
    return expected && chain == Raw(*expected);
}
bool Shape(const Record& record)
{
    constexpr std::array<unsigned char,4> magic{'P','R','F',1};
    return record.version==1 && IsCandidateChain(record.chain) &&
        std::any_of(record.commitment.begin(),record.commitment.end(),[](auto b){return b!=0;}) &&
        std::equal(magic.begin(),magic.end(),record.encrypted.begin()) &&
        std::equal(record.chain.begin(),record.chain.end(),record.encrypted.begin()+4) &&
        std::equal(record.commitment.begin(),record.commitment.end(),record.encrypted.begin()+36);
}

bool LocalEncryptedWallet(::wallet::CWallet& owner)
{
    AssertLockHeld(owner.cs_wallet);
    return owner.GetDatabase().Format()=="sqlite" &&
        owner.IsWalletFlagSet(::wallet::WALLET_FLAG_DESCRIPTORS) &&
        !owner.IsWalletFlagSet(::wallet::WALLET_FLAG_DISABLE_PRIVATE_KEYS) &&
        !owner.IsWalletFlagSet(::wallet::WALLET_FLAG_EXTERNAL_SIGNER) &&
        owner.HasEncryptionKeys() && owner.HaveCryptedKeys() && !owner.IsLocked();
}
::wallet::CKeyingMaterial Derive(const ::wallet::CKeyingMaterial& master,
    const Record& record)
{
    static constexpr unsigned char domain[]="NUMT-NATIVE-PROTECTED-WRAP-V1";
    ::wallet::CKeyingMaterial result(32);
    CHMAC_SHA256(master.data(),master.size()).Write(domain,sizeof(domain)-1)
        .Write(record.chain.data(),record.chain.size())
        .Write(record.commitment.data(),record.commitment.size()).Finalize(result.data());
    return result;
}
uint256 RecordIV(const Record& record)
{
    uint256 iv;
    std::copy(record.commitment.begin(),record.commitment.end(),iv.begin());
    return iv;
}
std::optional<wallet::PublicPair> Unwrap(const Record& record,
    const ::wallet::CKeyingMaterial& master,::wallet::CKeyingMaterial& wrap)
{
    if(master.size()!=32 || !Shape(record)) return {};
    const auto key=Derive(master,record);
    if(!::wallet::DecryptSecret(key,record.wrapped,RecordIV(record),wrap) ||
        wrap.size()!=32) return {};
    // The shared AEAD envelope authenticates the entire recovered keypair.
    // Successful CBC unpadding alone is never sufficient.
    return wallet::recover_public(record.chain,record.commitment,wrap,record.encrypted);
}
}
// Native custody follows the activated, authenticated chain; recognition
// of a wallet record alone is never an activation signal.
bool CustodyAvailable(ChainstateManager& manager) noexcept
{
    try {
        LOCK(cs_main);
        const auto* tip=manager.ActiveChainstate().m_chain.Tip();
        const auto* boundary=tip && tip->nHeight>=numoneta::historical::TIP_HEIGHT ?
            tip->GetAncestor(numoneta::historical::TIP_HEIGHT):nullptr;
        return boundary && boundary->GetBlockHash()==uint256{numoneta::historical::TIP} &&
            tip==manager.m_best_header && tip->IsValid(BLOCK_VALID_SCRIPTS) &&
            !manager.m_blockman.LoadingBlocks() &&
            (::wallet::KNOWN_WALLET_FLAGS & ::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD) &&
            tip && !manager.IsInitialBlockDownload() &&
            IsCandidateChain(Raw(manager.GetConsensus().hashGenesisBlock)) &&
            manager.GetConsensus().NumonetaShieldActive(tip->nHeight) &&
            (GetBlockScriptFlags(*tip,manager)&SCRIPT_VERIFY_WITNESS);
    } catch (...) { return false; }
}

bool ValidateRecord(::wallet::DatabaseBatch& batch,bool flagged) noexcept
{
    try {
        if(!flagged) return !batch.Exists(RECORD_KEY);
        Record record;
        return batch.Read(RECORD_KEY,record) && Shape(record);
    } catch(...) {return false;}
}


std::optional<CScript> TrackedScript(::wallet::CWallet& owner) noexcept
{
    try {
        AssertLockHeld(owner.cs_wallet);
        if (!owner.IsWalletFlagSet(::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD)) return {};
        auto batch=owner.GetDatabase().MakeBatch();
        Record record;
        if (!batch->Read(RECORD_KEY,record) || !Shape(record)) return {};
        return CScript()<<OP_2<<std::vector<unsigned char>(record.commitment.begin(),record.commitment.end());
    } catch(...) {return {};}
}

bool MarkCoverage(::wallet::CWallet& owner,const uint256& scanned_tip) noexcept
{
    try {
        AssertLockHeld(owner.cs_wallet);
        const auto script=TrackedScript(owner);
        if(!script || scanned_tip.IsNull()) return false;
        auto batch=owner.GetDatabase().MakeBatch();
        return batch->Write(std::string{"numoneta-protected-coverage-v1"},std::make_pair(*script,scanned_tip));
    } catch(...) {return false;}
}

// Internal staged routines. No public callers; mandatory flag remains
// unrecognized until loader and tracking integration is complete.
namespace {
[[maybe_unused]] std::optional<wallet::PublicPair> CreateRecordHeld(::wallet::CWallet& owner,const uint256& genesis) noexcept
{
    try {
        TRY_LOCK(owner.cs_wallet, wallet_lock);
        if (!wallet_lock) return {};
        const auto chain=Raw(genesis);
        if (!(::wallet::KNOWN_WALLET_FLAGS & ::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD) ||
            !IsCandidateChain(chain) || !LocalEncryptedWallet(owner) ||
            owner.IsWalletFlagSet(::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD)) return {};
        std::optional<wallet::PublicPair> result;
        const auto flags=owner.GetWalletFlags() | ::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD;
        const bool ok=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master){
            if(master.size()!=32) return false;
            ::wallet::CKeyingMaterial wrap(32);
            GetStrongRandBytes(wrap);
            const auto created=wallet::generate(chain,wrap);
            if(!created) return false;
            Record record;
            record.chain=chain;
            record.commitment=created->public_pair.commitment;
            record.encrypted=created->encrypted;
            const auto key=Derive(master,record);
            std::vector<unsigned char> ciphertext;
            if(!Shape(record) || !::wallet::EncryptSecret(key,wrap,RecordIV(record),ciphertext) ||
                ciphertext.size()!=record.wrapped.size()) return false;
            std::copy(ciphertext.begin(),ciphertext.end(),record.wrapped.begin());
            // Validate the exact persisted form before exposing a public key.
            ::wallet::CKeyingMaterial recovered;
            if(!Unwrap(record,master,recovered)) return false;
            auto batch=owner.GetDatabase().MakeBatch();
            if(!batch->TxnBegin()) return false;
            if(!ValidateRecord(*batch,false) ||
                !batch->Write(RECORD_KEY,record,false) ||
                !batch->Write(::wallet::DBKeys::FLAGS,flags) ||
                !batch->TxnCommit()) {
                if(batch->HasActiveTxn()) batch->TxnAbort();
                return false;
            }
            // The flag and record were committed in the same native DB
            // transaction. In-memory state follows only after commit.
            if(!owner.LoadWalletFlags(flags)) return false;
            result=created->public_pair;
            return true;
        });
        return ok?result:std::nullopt;
    } catch(...) {return {};}
}

[[maybe_unused]] std::optional<wallet::PublicPair> RecoverRecordHeld(::wallet::CWallet& owner,const uint256& genesis) noexcept
{
    try {
        TRY_LOCK(owner.cs_wallet, wallet_lock);
        if (!wallet_lock) return {};
        const auto chain=Raw(genesis);
        if(!IsCandidateChain(chain) || !LocalEncryptedWallet(owner) ||
            !owner.IsWalletFlagSet(::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD)) return {};
        Record record;
        {
            auto batch=owner.GetDatabase().MakeBatch();
            if(!batch->Read(RECORD_KEY,record) || record.chain!=chain || !Shape(record)) return {};
        }
        std::optional<wallet::PublicPair> result;
        const bool ok=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master){
            ::wallet::CKeyingMaterial wrap;
            result=Unwrap(record,master,wrap);
            return result.has_value();
        });
        return ok?result:std::nullopt;
    } catch(...) {return {};}
}

}
}

namespace profundus::wallet_lab {
RecordKey Key(const tx::Digest& chain,const tx::Digest& commitment) {
    return {"profundus-lab-envelope-v1",{chain,commitment}};
}
bool Store(::wallet::DatabaseBatch& batch,const tx::Digest& chain,
    const tx::Digest& commitment,tx::Bytes wrapping_key,const wallet::Envelope& encrypted) noexcept {
    try {
        if(!batch.HasActiveTxn() ||
           !wallet::recover_public(chain,commitment,wrapping_key,encrypted)) return false;
        return batch.Write(Key(chain,commitment),Record{1,encrypted},false);
    } catch(...) { return false; }
}
std::optional<Record> ReadEncrypted(::wallet::DatabaseBatch& batch,
    const tx::Digest& chain,const tx::Digest& commitment) noexcept {
    try {
        Record record;
        if(!batch.Read(Key(chain,commitment),record)) return std::nullopt;
        return record;
    } catch(...) { return std::nullopt; }
}
std::optional<wallet::PublicPair> Recover(::wallet::DatabaseBatch& batch,
    const tx::Digest& chain,const tx::Digest& commitment,tx::Bytes wrapping_key) noexcept {
    const auto record=ReadEncrypted(batch,chain,commitment);
    if(!record) return std::nullopt;
    return wallet::recover_public(chain,commitment,wrapping_key,record->encrypted);
}
std::optional<std::vector<std::uint8_t>> Sign(::wallet::DatabaseBatch& batch,
    const tx::Digest& chain,const tx::Digest& commitment,const tx::Digest& spending,
    tx::Bytes wrapping_key) noexcept {
    const auto record=ReadEncrypted(batch,chain,commitment);
    if(!record) return std::nullopt;
    return wallet::sign_candidate(chain,commitment,spending,wrapping_key,record->encrypted);
}

std::optional<SpendPreview> PreviewSpend(
    const CTransaction& transaction,const CCoinsViewCache& coins,
    const uint256& genesis,int spend_height,const tx::Digest& commitment,
    validation::LabEncoding encoding,bool allow_mature_forward_coinbase) noexcept {
    try {
        if(genesis.IsNull() || spend_height<=0 || !validation::known_encoding(encoding) ||
           transaction.IsCoinBase() || transaction.vin.empty() || transaction.vout.empty() ||
           transaction.vin.size()>tx::MAX_RECORDS || transaction.vout.size()>tx::MAX_RECORDS)
            return std::nullopt;
        const auto tip=coins.GetBestBlock();
        if(tip.IsNull()) return std::nullopt;
        // Reuse native duplicate-input, output-range and fee checks.
        TxValidationState state;
        if(!CheckTransaction(transaction,state)) return std::nullopt;
        std::vector<CTxOut> previous;
        previous.reserve(transaction.vin.size());
        for(const auto& input:transaction.vin) {
            if(!input.scriptSig.empty() || !input.scriptWitness.IsNull()) return std::nullopt;
            const auto coin=coins.GetCoin(input.prevout);
            if(!coin || coin->IsSpent() ||
               (coin->IsCoinBase() && (!allow_mature_forward_coinbase ||
                   !numoneta::CoinbaseMature(true,coin->nHeight,spend_height))) ||
               coin->nHeight>=static_cast<unsigned>(spend_height) ||
               !MoneyRange(coin->out.nValue)) return std::nullopt;
            const auto& script=coin->out.scriptPubKey;
            if(!validation::protected_script({script.data(),script.size()},encoding) ||
               !std::equal(commitment.begin(),commitment.end(),script.begin()+2))
                return std::nullopt;
            previous.push_back(coin->out);
        }
        CAmount fee{};
        if(!Consensus::CheckTxInputs(transaction,state,coins,spend_height,fee,MAX_MONEY,allow_mature_forward_coinbase)) return std::nullopt;
        std::vector<tx::Prevout> inputs;
        std::vector<tx::Output> outputs;
        inputs.reserve(transaction.vin.size());
        outputs.reserve(transaction.vout.size());
        for(std::size_t i=0;i<transaction.vin.size();++i) {
            const auto& in=transaction.vin[i];
            const auto& coin=previous[i];
            tx::Digest raw{};
            const auto hash=in.prevout.hash.ToUint256();
            std::copy(hash.begin(),hash.end(),raw.begin());
            inputs.push_back({raw,in.prevout.n,static_cast<std::uint64_t>(coin.nValue),
                {coin.scriptPubKey.data(),coin.scriptPubKey.size()},in.nSequence});
        }
        for(const auto& out:transaction.vout)
            outputs.push_back({static_cast<std::uint64_t>(out.nValue),
                {out.scriptPubKey.data(),out.scriptPubKey.size()}});
        tx::Digest chain{},digest{};
        std::copy(genesis.begin(),genesis.end(),chain.begin());
        if(tx::transaction_commitment(chain,transaction.version,inputs,outputs,
            transaction.nLockTime,digest)!=tx::Result::ok || coins.GetBestBlock()!=tip)
            return std::nullopt;
        return SpendPreview{chain,commitment,digest,tip,spend_height,fee,encoding};
    } catch(...) { return std::nullopt; }
}
std::optional<CMutableTransaction> SignApprovedSpend(
    ::wallet::DatabaseBatch& batch,const CTransaction& unsigned_tx,
    const CCoinsViewCache& coins,const uint256& genesis,int spend_height,
    const SpendPreview& approved,CAmount max_fee,tx::Bytes wrapping_key) noexcept {
    try {
        if(!MoneyRange(max_fee) || wrapping_key.size()!=32) return std::nullopt;
        const auto current=PreviewSpend(unsigned_tx,coins,genesis,spend_height,
            approved.commitment,approved.encoding);
        if(!current || *current!=approved || current->fee>max_fee) return std::nullopt;
        // Read one encrypted record for the entire attempt, so the inputs
        // cannot be signed against different database snapshots.
        const auto record=ReadEncrypted(batch,current->chain,current->commitment);
        if(!record) return std::nullopt;
        CMutableTransaction staged(unsigned_tx);
        for(std::uint32_t i=0;i<staged.vin.size();++i) {
            tx::Digest bound{};
            if(tx::spending_commitment(current->transaction_digest,i,
                static_cast<std::uint32_t>(staged.vin.size()),bound)!=tx::Result::ok)
                return std::nullopt;
            const auto witness=wallet::sign_candidate(current->chain,current->commitment,
                bound,wrapping_key,record->encrypted);
            if(!witness) return std::nullopt;
            const auto fields=tx::parse_witness(*witness);
            if(!fields) return std::nullopt;
            for(const auto field:{fields->classical_key,fields->pq_key,
                                  fields->classical_signature,fields->pq_signature})
                staged.vin[i].scriptWitness.stack.emplace_back(field.begin(),field.end());
        }
        // The caller holds the relevant locks; also reject observed drift
        // before releasing the complete candidate transaction.
        const auto after=PreviewSpend(unsigned_tx,coins,genesis,spend_height,
            approved.commitment,approved.encoding);
        if(!after || *after!=approved) return std::nullopt;
        return staged;
    } catch(...) { return std::nullopt; }
}

}

// Held native payment and inventory candidates. No public entry points.
namespace profundus::wallet_native {
namespace {
// Caller holds cs_main and a successfully acquired wallet lock. Use
// the existing preview implementation with native origin-based coinbase
// maturity. Laboratory callers retain their original no-coinbase default.
std::optional<wallet_lab::SpendPreview> NativePreview(ChainstateManager& manager,
    ::wallet::CWallet& owner,const CTransaction& transaction,const Record& record)
{
    AssertLockHeld(cs_main);
    AssertLockHeld(owner.cs_wallet);
    auto& cs=manager.ActiveChainstate();
    auto* tip=cs.m_chain.Tip();
    auto* pool=cs.GetMempool();
    if(!tip || !pool || tip->nHeight==std::numeric_limits<int>::max() ||
        !CheckFinalTxAtTip(*tip,transaction)) return {};
    const auto& params=manager.GetConsensus();
    const auto& shield=params.numoneta_shield;
    if (!params.NumonetaShieldActive(tip->nHeight) ||
        !tx::charge(0,transaction.vin.size(),shield.protected_cost,shield.block_limit)) return {};
    {
        LOCK(pool->cs);
        for(const auto& in:transaction.vin)
            if(owner.IsLockedCoin(in.prevout) || pool->GetConflictTx(in.prevout)) return {};
    }
    const auto preview=wallet_lab::PreviewSpend(transaction,cs.CoinsTip(),
        manager.GetConsensus().hashGenesisBlock,tip->nHeight+1,record.commitment,
        validation::LabEncoding::regtest_v2,true);
    if(!preview) return {};
    const auto locks=CalculateLockPointsAtTip(tip,cs.CoinsTip(),transaction);
    if(!locks || !CheckSequenceLocksAtTip(tip,*locks)) return {};
    return preview;
}
std::optional<Record> NativeRecord(ChainstateManager& manager,::wallet::CWallet& owner)
{
    AssertLockHeld(cs_main);
    AssertLockHeld(owner.cs_wallet);
    const auto* tip=manager.ActiveChainstate().m_chain.Tip();
    if(!tip || !CustodyAvailable(manager) || owner.IsScanning() ||
        owner.GetLastBlockHash()!=tip->GetBlockHash() ||
        !LocalEncryptedWallet(owner) || !owner.HaveChain() ||
        !owner.IsWalletFlagSet(::wallet::WALLET_FLAG_NUMONETA_PROTECTED_RECORD) ||
        owner.chain().getBlockHash(0)!=manager.GetConsensus().hashGenesisBlock) return {};
    auto batch=owner.GetDatabase().MakeBatch();
    Record record;
    if(!batch->Read(RECORD_KEY,record) || !Shape(record) ||
        record.chain!=Raw(manager.GetConsensus().hashGenesisBlock)) return {};
    return record;
}
[[maybe_unused]] std::optional<CMutableTransaction> BuildProtectedPaymentHeld(ChainstateManager& manager,
    ::wallet::CWallet& owner,const std::vector<COutPoint>& points,
    const CScript& destination,CAmount amount,CAmount fee) noexcept
{
    try {
        LOCK(cs_main);
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if (!wallet_lock || points.empty() || points.size()>tx::MAX_RECORDS ||
            destination.empty() || destination.IsUnspendable() ||
            !MoneyRange(amount) || amount==0 || !MoneyRange(fee) ||
            fee>MAX_MONEY-amount) return {};
        const auto record=NativeRecord(manager,owner);
        if (!record) return {};
        const bool verified=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master){
            ::wallet::CKeyingMaterial wrap;
            return Unwrap(*record,master,wrap).has_value();
        });
        if (!verified) return {};
        const auto change=CScript()<<OP_2<<std::vector<unsigned char>(record->commitment.begin(),record->commitment.end());
        auto& coins=manager.ActiveChainstate().CoinsTip();
        CMutableTransaction payment;
        CAmount total{0};
        std::set<COutPoint> seen;
        for (const auto& point:points) {
            if (point.IsNull() || !seen.insert(point).second) return {};
            const auto coin=coins.GetCoin(point);
            if (!coin || coin->IsSpent() || coin->out.scriptPubKey!=change ||
                !MoneyRange(coin->out.nValue) || coin->out.nValue>MAX_MONEY-total) return {};
            total+=coin->out.nValue;
            payment.vin.emplace_back(point);
        }
        if (total<amount+fee) return {};
        payment.vout.emplace_back(amount,destination);
        if (const auto surplus=total-amount-fee; surplus>0)
            payment.vout.emplace_back(surplus,change);
        // Reuse native ownership, maturity, sequence, budget and reservation
        // checks. Never silently add a dust remainder to the requested fee.
        const auto preview=NativePreview(manager,owner,CTransaction(payment),*record);
        if (!preview || preview->fee!=fee) return {};
        const auto* pool=manager.ActiveChainstate().GetMempool();
        if (!pool || (fee>0 && !GetDust(CTransaction(payment),pool->m_opts.dust_relay_feerate).empty()))
            return {}; // reject unrelayable fee-bearing dust before approval
        return payment;
    } catch (...) { return {}; }
}
[[maybe_unused]] std::optional<wallet_lab::SpendPreview> PreviewSpendHeld(ChainstateManager& manager,
    ::wallet::CWallet& owner,const CTransaction& transaction) noexcept
{
    try {
        LOCK(cs_main);
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if(!wallet_lock) return {};
        const auto record=NativeRecord(manager,owner);
        if(!record) return {};
        const bool verified=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master){
            ::wallet::CKeyingMaterial wrap;
            return Unwrap(*record,master,wrap).has_value();
        });
        return verified?NativePreview(manager,owner,transaction,*record):std::nullopt;
    } catch(...) {return {};}
}
[[maybe_unused]] std::optional<CMutableTransaction> SignSpendHeld(ChainstateManager& manager,
    ::wallet::CWallet& owner,const CTransaction& transaction,const uint256& approved_tip,
    const tx::Digest& approved_digest,CAmount max_fee) noexcept
{
    try {
        LOCK(cs_main);
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if(!wallet_lock || !MoneyRange(max_fee)) return {};
        const auto record=NativeRecord(manager,owner);
        if(!record) return {};
        const auto preview=NativePreview(manager,owner,transaction,*record);
        if(!preview || preview->tip!=approved_tip ||
            preview->transaction_digest!=approved_digest || preview->fee>max_fee) return {};
        CMutableTransaction staged(transaction);
        const bool signed_all=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master){
            ::wallet::CKeyingMaterial wrap;
            if(!Unwrap(*record,master,wrap)) return false;
            for(uint32_t i=0;i<staged.vin.size();++i) {
                tx::Digest bound{};
                if(tx::spending_commitment(preview->transaction_digest,i,
                    static_cast<uint32_t>(staged.vin.size()),bound)!=tx::Result::ok) return false;
                const auto witness=wallet::sign_candidate(record->chain,record->commitment,
                    bound,wrap,record->encrypted);
                if(!witness) return false;
                const auto fields=tx::parse_witness(*witness);
                if(!fields) return false;
                for(const auto field:{fields->classical_key,fields->pq_key,
                    fields->classical_signature,fields->pq_signature})
                    staged.vin[i].scriptWitness.stack.emplace_back(field.begin(),field.end());
            }
            return true;
        });
        if(!signed_all || owner.IsLocked() ||
            NativePreview(manager,owner,transaction,*record)!=preview) return {};
        // Release no partial signature; the caller separately checks native
        // mempool policy before returning the complete transaction.
        return staged;
    } catch(...) {return {};}
}
[[maybe_unused]] std::optional<ProtectedBalance> InspectOutputsHeld(ChainstateManager& manager,
    ::wallet::CWallet& owner,const std::vector<COutPoint>& points) noexcept
{
    try {
        LOCK(cs_main);
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if(!wallet_lock || points.size()>tx::MAX_RECORDS) return {};
        const auto record=NativeRecord(manager,owner);
        if(!record) return {};
        const bool verified=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master){
            ::wallet::CKeyingMaterial wrap;
            return Unwrap(*record,master,wrap).has_value();
        });
        if(!verified) return {};
        auto& cs=manager.ActiveChainstate();
        auto* tip=cs.m_chain.Tip();
        auto* pool=cs.GetMempool();
        if(!tip || !pool) return {};
        const auto script=CScript()<<OP_2<<std::vector<unsigned char>(record->commitment.begin(),record->commitment.end());
        ProtectedBalance snapshot{tip->GetBlockHash()};
        std::set<COutPoint> seen;
        CAmount total{};
        auto add=[&](CAmount& bucket,CAmount value){
            if(!MoneyRange(value) || value>MAX_MONEY-total) return false;
            total+=value;bucket+=value;return true;
        };
        LOCK(pool->cs);
        for(const auto& point:points) {
            if(!seen.insert(point).second) return {};
            const bool reserved=pool->GetConflictTx(point)!=nullptr;
            const auto coin=cs.CoinsTip().GetCoin(point);
            if(coin && !coin->IsSpent() && coin->out.scriptPubKey==script) {
                auto* bucket=&snapshot.available_verified;
                if(coin->IsCoinBase() && !numoneta::CoinbaseMature(true,coin->nHeight,int64_t{tip->nHeight}+1))
                    bucket=&snapshot.confirmed_coinbase_held;
                else if(reserved || owner.IsLockedCoin(point)) bucket=&snapshot.confirmed_reserved;
                if(!add(*bucket,coin->out.nValue)) return {};
            } else if(const auto pending=pool->get(point.hash);
                pending && point.n<pending->vout.size() && pending->vout[point.n].scriptPubKey==script && !reserved) {
                if(!add(snapshot.pending_incoming,pending->vout[point.n].nValue)) return {};
            } else ++snapshot.absent_or_unrelated;
        }
        return snapshot;
    } catch(...) {return {};}
}
}
}

namespace profundus::wallet_native {
std::optional<wallet::PublicPair> GetProtectedRecord(
    ChainstateManager& manager,::wallet::CWallet& owner,bool create) noexcept
{
    try {
        LOCK(cs_main);
        if (!CustodyAvailable(manager)) return {};
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if (!wallet_lock || !owner.HaveChain() || owner.IsScanning() ||
            owner.chain().getBlockHash(0)!=manager.GetConsensus().hashGenesisBlock ||
            owner.GetLastBlockHash()!=manager.ActiveChainstate().m_chain.Tip()->GetBlockHash()) return {};
        const auto& genesis=manager.GetConsensus().hashGenesisBlock;
        return create?CreateRecordHeld(owner,genesis):RecoverRecordHeld(owner,genesis);
    } catch (...) { return {}; }
}

std::optional<CMutableTransaction> BuildProtectedPayment(
    ChainstateManager& manager,::wallet::CWallet& owner,const std::vector<COutPoint>& points,
    const CScript& destination,CAmount amount,CAmount fee) noexcept
{
    try {
        LOCK(cs_main);
        if (!CustodyAvailable(manager)) return {};
        return BuildProtectedPaymentHeld(manager,owner,points,destination,amount,fee);
    } catch (...) { return {}; }
}

std::optional<wallet_lab::SpendPreview> PreviewSpend(
    ChainstateManager& manager,::wallet::CWallet& owner,const CTransaction& transaction) noexcept
{
    try {
        LOCK(cs_main);
        if (!CustodyAvailable(manager)) return {};
        return PreviewSpendHeld(manager,owner,transaction);
    } catch (...) { return {}; }
}

std::optional<CMutableTransaction> SignSpend(
    ChainstateManager& manager,::wallet::CWallet& owner,const CTransaction& transaction,
    const uint256& approved_tip,const tx::Digest& approved_digest,CAmount max_fee) noexcept
{
    try {
        LOCK(cs_main);
        if (!CustodyAvailable(manager)) return {};
        return SignSpendHeld(manager,owner,transaction,approved_tip,approved_digest,max_fee);
    } catch (...) { return {}; }
}
}

namespace profundus::wallet_native {
namespace {
bool MatureProtectedStake(const Coin& coin,const Consensus::Params& params,int height)
{
    return !coin.IsSpent() && coin.ValidStakeEligibility() &&
        coin.nHeight>=numoneta::RANDOMX_ACTIVATION_HEIGHT &&
        params.numoneta_minimum_eligible>0 && params.numoneta_stake_maturity>0 &&
        coin.stake_eligible>=params.numoneta_minimum_eligible &&
        int64_t{height}-coin.nHeight>=params.numoneta_stake_maturity &&
        (!coin.IsCoinBase() || numoneta::CoinbaseMature(true,coin.nHeight,height));
}
}
std::optional<CBlock> BuildStakeCandidate(ChainstateManager& manager,
    ::wallet::CWallet& owner,const COutPoint& point) noexcept
{
    using namespace numoneta::candidate;
    try {
        LOCK(cs_main);
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if (!wallet_lock || manager.m_interrupt || point.IsNull() || owner.IsLockedCoin(point)) return {};
        const auto record=NativeRecord(manager,owner);
        if (!record) return {};
        auto& cs=manager.ActiveChainstate();
        auto* parent=cs.m_chain.Tip();
        auto* pool=cs.GetMempool();
        const auto& params=manager.GetConsensus();
        if (!parent || !pool || parent->nHeight==std::numeric_limits<int>::max() ||
            parent->nHeight<numoneta::RANDOMX_ACTIVATION_HEIGHT) return {};
        const int height=parent->nHeight+1;
        const auto policy=ConfiguredStakePolicy(params);
        const auto difficulty=ConfiguredHybridDifficulty(params);
        const auto development=DevelopmentScript(params);
        auto& coins=cs.CoinsTip();
        const auto history=RestitutionParentRecord(*parent,coins,params);
        const auto principal=coins.GetCoin(point);
        const CScript script=CScript()<<OP_2<<std::vector<unsigned char>(record->commitment.begin(),record->commitment.end());
        if (!policy || !difficulty || !development || !history || !principal ||
            principal->out.scriptPubKey!=script || script==*development ||
            !MatureProtectedStake(*principal,params,height)) return {};
        {
            LOCK(pool->cs);
            if (pool->GetConflictTx(point)) return {};
        }
        const auto bits=NextHybridBits(*difficulty,*history,true,policy->minimum_eligible);
        const auto time=GetTime() & ~int64_t{policy->timestamp_mask};
        if (!bits || time<=0 || time>std::numeric_limits<uint32_t>::max() ||
            !CheckSelectiveKernel(*policy,*parent,coins,point,history->history.modifier,
                static_cast<uint32_t>(time),*bits)) return {};
        const auto reward=MaximumProofReward(height,params,history->history,true);
        if (!reward || reward->split.public_reward<=0) return {};
        CBlock block;
        block.nVersion=static_cast<int32_t>(0x20000000U|STAKE_VERSION_BIT);
        block.hashPrevBlock=parent->GetBlockHash();
        block.nTime=static_cast<uint32_t>(time);
        block.nBits=*bits;
        block.nNonce=0;
        CMutableTransaction cb;
        cb.vin.resize(1);
        cb.vin[0].prevout.SetNull();
        cb.vin[0].scriptSig=CScript()<<height<<OP_0;
        cb.vout.emplace_back(0,CScript()<<OP_RETURN);
        block.vtx.push_back(MakeTransactionRef(cb));
        // Adapt Uminta's protected producer; NUMT's own reward and marker.
        // Initial stake templates deliberately contain no ordinary fees.
        CMutableTransaction stake;
        stake.vin.emplace_back(point);
        stake.vout.emplace_back(0,StakeMarker(block,height));
        stake.vout.push_back(principal->out);
        stake.vout.emplace_back(reward->split.public_reward,script);
        if (reward->split.development)
            stake.vout.emplace_back(reward->split.development,*development);
        if (!AccountStakeClaim(CTransaction(stake),*principal,*reward,*development,
                history->history.ordinary_issued,0)) return {};
        const bool signed_block=owner.WithEncryptionKey([&](const ::wallet::CKeyingMaterial& master) {
            ::wallet::CKeyingMaterial wrap;
            if (!Unwrap(*record,master,wrap)) return false;
            const std::array<tx::Prevout,1> inputs{{{Raw(point.hash.ToUint256()),point.n,
                static_cast<uint64_t>(principal->out.nValue),
                {script.data(),script.size()},stake.vin[0].nSequence}}};
            std::vector<tx::Output> outputs;
            for (const auto& output:stake.vout)
                outputs.push_back({static_cast<uint64_t>(output.nValue),
                    {output.scriptPubKey.data(),output.scriptPubKey.size()}});
            tx::Digest digest{},bound{};
            if (tx::transaction_commitment(record->chain,stake.version,inputs,outputs,
                    stake.nLockTime,digest)!=tx::Result::ok ||
                tx::spending_commitment(digest,0,1,bound)!=tx::Result::ok) return false;
            const auto signed_input=wallet::sign_candidate(record->chain,record->commitment,
                bound,wrap,record->encrypted);
            if (!signed_input) return false;
            const auto fields=tx::parse_witness(*signed_input);
            if (!fields) return false;
            for (const auto field:{fields->classical_key,fields->pq_key,
                    fields->classical_signature,fields->pq_signature})
                stake.vin[0].scriptWitness.stack.emplace_back(field.begin(),field.end());
            block.vtx.push_back(MakeTransactionRef(stake));
            manager.GenerateCoinbaseCommitment(block,parent);
            block.hashMerkleRoot=BlockMerkleRoot(block);
            const auto signature=wallet::sign_candidate(record->chain,record->commitment,
                Raw(StakeHeaderDigest(params.hashGenesisBlock,block)),wrap,record->encrypted);
            if (!signature || signature->size()!=PROTECTED_STAKE_WITNESS_BYTES) return false;
            block.stake_signature.assign(signature->begin(),signature->end());
            return true;
        });
        if (!signed_block || owner.IsLocked() || manager.m_interrupt ||
            !TestBlockValidity(cs,block,true,true).IsValid()) return {};
        block.fChecked=false;
        block.m_checked_merkle_root=false;
        block.m_checked_witness_commitment=false;
        return block;
    } catch (...) { return {}; }
}

std::optional<TrackedInventory> InspectTracked(ChainstateManager& manager,::wallet::CWallet& owner) noexcept
{
    try {
        LOCK(cs_main);
        if (!CustodyAvailable(manager)) return {};
        TRY_LOCK(owner.cs_wallet,wallet_lock);
        if(!wallet_lock || owner.IsScanning()) return {};
        const auto script=TrackedScript(owner);
        if(!script || owner.IsMine(*script)) return {}; // no overlap with ordinary wallet accounting
        auto& cs=manager.ActiveChainstate();
        auto* tip=cs.m_chain.Tip();
        auto* pool=cs.GetMempool();
        if(!tip || !pool || owner.GetLastBlockHash()!=tip->GetBlockHash()) return {};
        std::vector<COutPoint> points;
        std::vector<std::pair<COutPoint,CAmount>> spendable;
        std::vector<COutPoint> eligible;
        CAmount eligible_amount{0};
        size_t tracked{};
        LOCK(pool->cs);
        for(const auto& [id,wtx]:owner.mapWallet) {
            if(!wtx.tx) return {};
            for(uint32_t n=0;n<wtx.tx->vout.size();++n) {
                if(wtx.tx->vout[n].scriptPubKey!=*script) continue;
                ++tracked;
                COutPoint point(id,n);
                const auto coin=cs.CoinsTip().GetCoin(point);
                if(coin && !coin->IsSpent() && coin->out.scriptPubKey==*script) {
                    points.push_back(point);
                    if ((!coin->IsCoinBase() || numoneta::CoinbaseMature(true,coin->nHeight,int64_t{tip->nHeight}+1)) &&
                        !owner.IsLockedCoin(point) && !pool->GetConflictTx(point) &&
                        MoneyRange(coin->out.nValue) && coin->out.nValue>0)
                    {
                        spendable.emplace_back(point,coin->out.nValue);
                        if (tip->nHeight<std::numeric_limits<int>::max() &&
                            MatureProtectedStake(*coin,manager.GetConsensus(),tip->nHeight+1)) {
                            if (coin->stake_eligible>MAX_MONEY-eligible_amount) return {};
                            eligible_amount+=coin->stake_eligible;
                            eligible.push_back(point);
                        }
                    }
                } else if(const auto pending=pool->get(id);
                    pending && n<pending->vout.size() && pending->vout[n].scriptPubKey==*script &&
                    !pool->GetConflictTx(point)) points.push_back(point);
                if(points.size()>tx::MAX_RECORDS) return {};
            }
        }
        // Pending credits are read from the actual mempool at this same
        // snapshot, even if an asynchronous wallet notification is pending.
        std::set<COutPoint> seen(points.begin(),points.end());
        for(const auto& ref:pool->entryAll()) {
            const auto& pending=ref.get().GetTx();
            for(uint32_t n=0;n<pending.vout.size();++n) {
                if(pending.vout[n].scriptPubKey!=*script) continue;
                COutPoint point(pending.GetHash(),n);
                if(!pool->GetConflictTx(point) && seen.insert(point).second) points.push_back(point);
                if(points.size()>tx::MAX_RECORDS) return {};
            }
        }
        const auto balance=InspectOutputsHeld(manager,owner,points);
        if(!balance || balance->tip!=tip->GetBlockHash()) return {};
        std::sort(spendable.begin(),spendable.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        CAmount available{0};
        for (const auto& entry:spendable) {
            if (entry.second>MAX_MONEY-available) return {};
            available+=entry.second;
        }
        if (available!=balance->available_verified) return {};
        std::pair<CScript,uint256> coverage;
        auto batch=owner.GetDatabase().MakeBatch();
        const auto* covered=batch->Read(std::string{"numoneta-protected-coverage-v1"},coverage) &&
            coverage.first==*script ? manager.m_blockman.LookupBlockIndex(coverage.second):nullptr;
        std::sort(eligible.begin(),eligible.end());
        return TrackedInventory{*balance,tracked,
            covered && cs.m_chain.Contains(covered),std::move(spendable),std::move(eligible),eligible_amount};
    } catch(...) {return {};}
}
}
