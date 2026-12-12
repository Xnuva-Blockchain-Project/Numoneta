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
#include <txmempool.h>
#include <script/interpreter.h>
#include <set>
#include <consensus/tx_verify.h>
#include <consensus/validation.h>
#include <algorithm>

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
    validation::LabEncoding encoding) noexcept {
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
            if(!coin || coin->IsSpent() || coin->IsCoinBase() ||
               coin->nHeight>=static_cast<unsigned>(spend_height) ||
               !MoneyRange(coin->out.nValue)) return std::nullopt;
            const auto& script=coin->out.scriptPubKey;
            if(!validation::protected_script({script.data(),script.size()},encoding) ||
               !std::equal(commitment.begin(),commitment.end(),script.begin()+2))
                return std::nullopt;
            previous.push_back(coin->out);
        }
        CAmount fee{};
        if(!Consensus::CheckTxInputs(transaction,state,coins,spend_height,fee)) return std::nullopt;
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
