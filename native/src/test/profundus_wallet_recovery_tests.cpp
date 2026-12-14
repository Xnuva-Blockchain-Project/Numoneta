// SPDX-License-Identifier: MIT
// Reused Aurzola disposable SQLite recovery fixture, bound to Duprezo regtest.
// Never opens production wallets or broadcasts transactions.
#include <node/profundus_adapter.h>
#include <wallet/profundus_records.h>
#include <wallet/sqlite.h>
#include <wallet/crypter.h>
#include <coins.h>
#include <validation.h>
#include <test/util/setup_common.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <memory>
#include <vector>

BOOST_FIXTURE_TEST_SUITE(profundus_wallet_recovery_tests, RegTestingSetup)
BOOST_AUTO_TEST_CASE(native_coins_view_recovery_and_spend)
{
    using namespace profundus;
    struct WrappingKey {
        std::array<std::uint8_t,32> bytes{};
        ~WrappingKey(){OPENSSL_cleanse(bytes.data(),bytes.size());}
    } wrapping;
    BOOST_REQUIRE(RAND_priv_bytes(wrapping.bytes.data(),32)==1);
    const auto genesis=m_node.chainman->GetConsensus().hashGenesisBlock;
    BOOST_REQUIRE_EQUAL(genesis.GetHex(),"2d95b3b13732ae491122eaacd12098b297ddbb0180f0f6bdfaeee555be491aae");
    uint256 txid{};
    txid.begin()[0]=9;
    tx::Digest chain{}, raw_txid{};
    std::copy(genesis.begin(),genesis.end(),chain.begin());
    std::copy(txid.begin(),txid.end(),raw_txid.begin());
    const auto created=profundus::wallet::generate(chain,wrapping.bytes);
    BOOST_REQUIRE(created.has_value());
    const auto& commitment=created->public_pair.commitment;
    // F2O: exercise the real wallet DB backend on disposable fixture
    // directories only. These keys are test labels, not wallet record
    // names or a production schema. F2P wraps the disposable wrapping key
    // through the existing native wallet crypter, for a laboratory recovery
    // exercise only. No production KDF or record format is chosen.
    const auto source_dir=m_path_root/"profundus-fixture-source";
    const auto backup_dir=m_path_root/"profundus-fixture-backup";
    BOOST_REQUIRE(fs::create_directory(source_dir));
    BOOST_REQUIRE(fs::create_directory(backup_dir));
    ::wallet::DatabaseOptions options;
    options.require_format=::wallet::DatabaseFormat::SQLITE;
    options.require_create=true;
    options.use_unsafe_sync=false;
    ::wallet::DatabaseStatus status{};
    bilingual_str error;
    const auto record_key=wallet_lab::Key(chain,commitment);
    const std::string aborted_key="profundus-fixture-uncommitted";
    const std::string wrap_record_key="profundus-fixture-wrapped-key";
    const SecureString passphrase{"disposable Profundus fixture passphrase"};
    const SecureString wrong_passphrase{"different disposable fixture passphrase"};
    {
        ::wallet::CMasterKey wrapped;
        wrapped.vchSalt.resize(::wallet::WALLET_CRYPTO_SALT_SIZE);
        BOOST_REQUIRE(RAND_bytes(wrapped.vchSalt.data(),wrapped.vchSalt.size())==1);
        ::wallet::CCrypter crypter;
        BOOST_REQUIRE(crypter.SetKeyFromPassphrase(passphrase,wrapped.vchSalt,
            wrapped.nDeriveIterations,wrapped.nDerivationMethod));
        ::wallet::CKeyingMaterial secret(wrapping.bytes.begin(),wrapping.bytes.end());
        BOOST_REQUIRE(crypter.Encrypt(secret,wrapped.vchCryptedKey));
        // Use the native serialization for the test-only outer wrapping
        // record. The encrypted hybrid envelope authenticates the recovered
        // key; successful CBC padding alone is never recovery evidence.
        auto db=::wallet::MakeSQLiteDatabase(source_dir,options,status,error);
        BOOST_REQUIRE(db && status==::wallet::DatabaseStatus::SUCCESS);
        auto batch=db->MakeBatch();
        BOOST_CHECK(!wallet_lab::Store(*batch,chain,commitment,wrapping.bytes,created->encrypted));
        BOOST_REQUIRE(batch->TxnBegin());
        BOOST_REQUIRE(batch->Write(wrap_record_key,wrapped,false));
        auto wrong_chain=chain;
        wrong_chain[0]^=1;
        BOOST_CHECK(!wallet_lab::Store(*batch,wrong_chain,commitment,wrapping.bytes,created->encrypted));
        BOOST_REQUIRE(wallet_lab::Store(*batch,chain,commitment,wrapping.bytes,created->encrypted));
        BOOST_CHECK(!wallet_lab::Store(*batch,chain,commitment,wrapping.bytes,created->encrypted));
        BOOST_REQUIRE(wallet_lab::Recover(*batch,chain,commitment,wrapping.bytes).has_value());
        BOOST_REQUIRE(batch->TxnCommit());
    }
    // Explicitly clear the original plaintext wrapping buffer; all subsequent
    // signing must use a key reconstructed from the reopened backup.
    OPENSSL_cleanse(wrapping.bytes.data(),wrapping.bytes.size());
    options.require_create=false;
    options.require_existing=true;
    const std::vector<std::uint8_t> original(created->encrypted.begin(),created->encrypted.end());
    auto db=::wallet::MakeSQLiteDatabase(source_dir,options,status,error);
    BOOST_REQUIRE(db && status==::wallet::DatabaseStatus::SUCCESS);
    {
        auto batch=db->MakeBatch();
        BOOST_REQUIRE(!batch->Write(record_key,wallet_lab::Record{1,created->encrypted},false));
        BOOST_REQUIRE(batch->Exists(wrap_record_key));
        BOOST_REQUIRE(batch->TxnBegin());
        auto modified=created->encrypted;
        modified.back()^=1;
        BOOST_REQUIRE(batch->Write(record_key,wallet_lab::Record{1,modified},true));
        BOOST_REQUIRE(batch->Write(aborted_key,modified,false));
        // Destruction of an uncommitted native batch must roll back.
    }
    db.reset();
    options.require_create=false;
    options.require_existing=true;
    BOOST_REQUIRE(fs::exists(::wallet::SQLiteDataFile(source_dir)));
    db=::wallet::MakeSQLiteDatabase(source_dir,options,status,error);
    BOOST_REQUIRE(db && status==::wallet::DatabaseStatus::SUCCESS);
    {
        auto batch=db->MakeBatch();
        const auto readback=wallet_lab::ReadEncrypted(*batch,chain,commitment);
        BOOST_REQUIRE(readback.has_value());
        BOOST_CHECK(readback->encrypted==created->encrypted);
        BOOST_CHECK(!batch->Exists(aborted_key));
    }
    const auto backup_path=::wallet::SQLiteDataFile(backup_dir);
    BOOST_REQUIRE(!fs::exists(backup_path));
    BOOST_REQUIRE(db->Backup(fs::PathToString(backup_path)));
    db.reset();
    BOOST_REQUIRE(fs::exists(backup_path));
    std::vector<std::uint8_t> restored_envelope;
    ::wallet::CMasterKey restored_wrap;
    {
        auto restored_db=::wallet::MakeSQLiteDatabase(backup_dir,options,status,error);
        BOOST_REQUIRE(restored_db && status==::wallet::DatabaseStatus::SUCCESS);
        auto batch=restored_db->MakeBatch();
        const auto restored_record=wallet_lab::ReadEncrypted(*batch,chain,commitment);
        BOOST_REQUIRE(restored_record.has_value());
        restored_envelope.assign(restored_record->encrypted.begin(),restored_record->encrypted.end());
        BOOST_REQUIRE(batch->Read(wrap_record_key,restored_wrap));
        BOOST_CHECK(!batch->Exists(aborted_key));
        BOOST_REQUIRE(restored_envelope==original);
    }
    // Check bounded known fixture parameters before invoking the legacy
    // crypter. Do not treat untrusted KDF metadata as safe work parameters.
    BOOST_REQUIRE_EQUAL(restored_wrap.nDerivationMethod,0U);
    BOOST_REQUIRE_EQUAL(restored_wrap.nDeriveIterations,::wallet::CMasterKey::DEFAULT_DERIVE_ITERATIONS);
    BOOST_REQUIRE_EQUAL(restored_wrap.vchSalt.size(),::wallet::WALLET_CRYPTO_SALT_SIZE);
    BOOST_REQUIRE(restored_wrap.vchOtherDerivationParameters.empty());
    BOOST_REQUIRE_EQUAL(restored_wrap.vchCryptedKey.size(),48U);
    auto recover_wrap=[&](const SecureString& password,const ::wallet::CMasterKey& record,
                          ::wallet::CKeyingMaterial& output) {
        ::wallet::CCrypter crypter;
        return crypter.SetKeyFromPassphrase(password,record.vchSalt,
            record.nDeriveIterations,record.nDerivationMethod) &&
            crypter.Decrypt(record.vchCryptedKey,output) && output.size()==32 &&
            profundus::wallet::recover_public(chain,commitment,output,restored_envelope).has_value();
    };
    {
        ::wallet::CKeyingMaterial wrong;
        BOOST_CHECK(!recover_wrap(wrong_passphrase,restored_wrap,wrong));
        auto damaged=restored_wrap;
        // Alter the first CBC ciphertext block (not padding-only bytes).
        damaged.vchCryptedKey[0]^=1;
        ::wallet::CKeyingMaterial tampered;
        BOOST_CHECK(!recover_wrap(passphrase,damaged,tampered));
    }
    ::wallet::CKeyingMaterial recovered;
    BOOST_REQUIRE(recover_wrap(passphrase,restored_wrap,recovered));
    BOOST_REQUIRE_EQUAL(recovered.size(),wrapping.bytes.size());
    std::copy(recovered.begin(),recovered.end(),wrapping.bytes.begin());
    const auto restored_pair=profundus::wallet::recover_public(chain,commitment,
        wrapping.bytes,restored_envelope);
    BOOST_REQUIRE(restored_pair.has_value());
    BOOST_CHECK(restored_pair->classical==created->public_pair.classical);
    BOOST_CHECK(restored_pair->post_quantum==created->public_pair.post_quantum);

    std::array<std::uint8_t,34> fixture{};
    fixture[0]=validation::FIXTURE_MARKER;fixture[1]=32;
    std::copy(commitment.begin(),commitment.end(),fixture.begin()+2);
    const CScript previous_script(fixture.begin(),fixture.end());
    const COutPoint outpoint(Txid::FromUint256(txid),0);
    CCoinsView base;
    CCoinsViewCache coins(&base);
    coins.AddCoin(outpoint,Coin{CTxOut{1000,previous_script},1,false},false);
    uint256 approved_tip=genesis;
    approved_tip.begin()[0]^=1;
    coins.SetBestBlock(approved_tip);
    CMutableTransaction mtx;
    mtx.version=2;mtx.nLockTime=0;
    mtx.vin.emplace_back(outpoint);
    mtx.vin[0].nSequence=1;
    const std::array<std::uint8_t,1> destination{0x51};
    mtx.vout.emplace_back(900,CScript(destination.begin(),destination.end()));
    const std::array prevouts{tx::Prevout{raw_txid,0,1000,fixture,1}};
    const std::array outputs{tx::Output{900,destination}};
    tx::Digest digest{},spending{};
    BOOST_REQUIRE(tx::transaction_commitment(chain,2,prevouts,outputs,0,digest)==tx::Result::ok);
    BOOST_REQUIRE(tx::spending_commitment(digest,0,1,spending)==tx::Result::ok);
    // The primary spend now signs directly from the reopened native record.
    auto restored_db=::wallet::MakeSQLiteDatabase(backup_dir,options,status,error);
    BOOST_REQUIRE(restored_db && status==::wallet::DatabaseStatus::SUCCESS);
    auto stored_witness=[&]() {
        auto batch=restored_db->MakeBatch();
        BOOST_CHECK(!wallet_lab::Sign(*batch,chain,commitment,spending,{}).has_value());
        auto wrong=wrapping.bytes;
        wrong[0]^=1;
        BOOST_CHECK(!wallet_lab::Sign(*batch,chain,commitment,spending,wrong).has_value());
        OPENSSL_cleanse(wrong.data(),wrong.size());
        auto other=commitment;
        other[0]^=1;
        BOOST_CHECK(!wallet_lab::ReadEncrypted(*batch,chain,other).has_value());
        BOOST_CHECK(!wallet_lab::Sign(*batch,chain,other,spending,wrapping.bytes).has_value());
        BOOST_REQUIRE(batch->TxnBegin());
        BOOST_REQUIRE(batch->Write(record_key,wallet_lab::Record{2,created->encrypted},true));
        BOOST_CHECK(!wallet_lab::ReadEncrypted(*batch,chain,commitment).has_value());
        BOOST_REQUIRE(batch->TxnAbort());
        BOOST_REQUIRE(batch->TxnBegin());
        // Raw serialized record with trailing data must not silently decode.
        // DatabaseBatch::Write serializes its value; DataStream itself is
        // not a serializable value. A pair writes the record then one byte
        // without adding a container length prefix.
        const auto extended=std::make_pair(wallet_lab::Record{1,created->encrypted},std::uint8_t{0});
        BOOST_REQUIRE(batch->Write(record_key,extended,true));
        BOOST_CHECK(!wallet_lab::ReadEncrypted(*batch,chain,commitment).has_value());
        BOOST_REQUIRE(batch->TxnAbort());
        BOOST_REQUIRE(batch->TxnBegin());
        auto damaged=created->encrypted;
        damaged.back()^=1;
        BOOST_REQUIRE(batch->Write(record_key,wallet_lab::Record{1,damaged},true));
        BOOST_CHECK(!wallet_lab::Recover(*batch,chain,commitment,wrapping.bytes).has_value());
        BOOST_CHECK(!wallet_lab::Sign(*batch,chain,commitment,spending,wrapping.bytes).has_value());
        BOOST_REQUIRE(batch->TxnAbort());
        BOOST_REQUIRE(wallet_lab::Recover(*batch,chain,commitment,wrapping.bytes).has_value());
        return wallet_lab::Sign(*batch,chain,commitment,spending,wrapping.bytes);
    };
    const auto witness=stored_witness();
    restored_db.reset();
    BOOST_REQUIRE(witness.has_value());
    // F3D-F3F: bind approval to a complete native transaction and the
    // authenticated coins view, not a digest supplied to the raw signer.
    const CTransaction unsigned_one(mtx);
    const auto preview=wallet_lab::PreviewSpend(unsigned_one,coins,genesis,2,commitment,
        validation::LabEncoding::synthetic);
    BOOST_REQUIRE(preview.has_value());
    BOOST_CHECK(preview->transaction_digest==digest);
    BOOST_CHECK(preview->tip==approved_tip);
    BOOST_CHECK_EQUAL(preview->fee,100);
    {
        auto db=::wallet::MakeSQLiteDatabase(backup_dir,options,status,error);
        BOOST_REQUIRE(db && status==::wallet::DatabaseStatus::SUCCESS);
        auto batch=db->MakeBatch();
        auto sign=[&](const CTransaction& item,const CCoinsViewCache& view,
                     const wallet_lab::SpendPreview& approval,CAmount cap,tx::Bytes key) {
            return wallet_lab::SignApprovedSpend(*batch,item,view,genesis,2,approval,cap,key);
        };
        BOOST_CHECK(!sign(unsigned_one,coins,*preview,99,wrapping.bytes));
        BOOST_CHECK(!sign(unsigned_one,coins,*preview,-1,wrapping.bytes));
        BOOST_CHECK(!sign(unsigned_one,coins,*preview,100,{}));
        auto wrong_key=wrapping.bytes;
        wrong_key[0]^=1;
        BOOST_CHECK(!sign(unsigned_one,coins,*preview,100,wrong_key));
        OPENSSL_cleanse(wrong_key.data(),wrong_key.size());
        auto altered=mtx;
        altered.vout[0].nValue--;
        BOOST_CHECK(!sign(CTransaction(altered),coins,*preview,1000,wrapping.bytes));
        altered=mtx;
        altered.vin[0].nSequence++;
        BOOST_CHECK(!sign(CTransaction(altered),coins,*preview,100,wrapping.bytes));
        altered=mtx;
        altered.vin[0].scriptWitness.stack.emplace_back(1,0);
        BOOST_CHECK(!sign(CTransaction(altered),coins,*preview,100,wrapping.bytes));
        altered=mtx;
        altered.vin.push_back(altered.vin.front());
        BOOST_CHECK(!wallet_lab::PreviewSpend(CTransaction(altered),coins,genesis,2,commitment,
            validation::LabEncoding::synthetic));
        auto wrong_approval=*preview;
        wrong_approval.chain[0]^=1;
        BOOST_CHECK(!sign(unsigned_one,coins,wrong_approval,100,wrapping.bytes));
        CCoinsViewCache stale(&coins);
        stale.SetBestBlock(genesis);
        BOOST_CHECK(!sign(unsigned_one,stale,*preview,100,wrapping.bytes));
        CCoinsViewCache missing(&coins);
        BOOST_REQUIRE(missing.SpendCoin(outpoint));
        BOOST_CHECK(!sign(unsigned_one,missing,*preview,100,wrapping.bytes));
        CCoinsViewCache changed_amount(&coins);
        BOOST_REQUIRE(changed_amount.SpendCoin(outpoint));
        changed_amount.AddCoin(outpoint,Coin{CTxOut{1001,previous_script},1,false},true);
        BOOST_CHECK(!sign(unsigned_one,changed_amount,*preview,1000,wrapping.bytes));
        const auto signed_tx=sign(unsigned_one,coins,*preview,100,wrapping.bytes);
        BOOST_REQUIRE(signed_tx.has_value());
        BOOST_CHECK(unsigned_one.vin[0].scriptWitness.IsNull());
        BOOST_CHECK(signed_tx->vin[0].scriptWitness.stack.size()==4);
        mtx=*signed_tx;
    }
    std::unique_ptr<secp256k1_context,decltype(&secp256k1_context_destroy)>
        ctx(secp256k1_context_create(SECP256K1_CONTEXT_NONE),secp256k1_context_destroy);
    pq::Provider provider;
    BOOST_REQUIRE(ctx && provider.ready());
    auto check=[&](bool active=true,validation::WorkBudget budget={0,5,5}){
        return core_adapter::CheckCandidate(CTransaction(mtx),coins,genesis,active,budget,ctx.get(),&provider).result;
    };
    BOOST_CHECK(check()==validation::Result::protected_inputs_valid);
    BOOST_CHECK(check(false)==validation::Result::inactive);
    using core_adapter::ClassifyCandidate;
    using D=core_adapter::CandidateDisposition;
    BOOST_CHECK(ClassifyCandidate(check())==D::continue_legacy);
    BOOST_CHECK(ClassifyCandidate(check(false))==D::defer_local);
    const auto unavailable=core_adapter::CheckCandidate(CTransaction(mtx),coins,genesis,
        true,{0,5,5},ctx.get(),nullptr);
    BOOST_CHECK(unavailable.result==validation::Result::local_error);
    BOOST_CHECK(ClassifyCandidate(unavailable.result)==D::defer_local);
    BOOST_CHECK(check(true,{0,5,4})==validation::Result::over_budget);

}
BOOST_AUTO_TEST_SUITE_END()
