// SPDX-License-Identifier: MIT
// Disposable native coins-view candidate; no protected output is mined or funded.
#include <node/profundus_adapter.h>
#include <wallet_keys.hpp>
#include <coins.h>
#include <consensus/validation.h>
#include <primitives/transaction.h>
#include <kernel/chainparams.h>
#include <util/translation.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <iostream>
#include <stdexcept>
const TranslateFn G_TRANSLATION_FUN{nullptr};
#define BOOST_REQUIRE(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
#define BOOST_CHECK(x) BOOST_REQUIRE(x)
#define BOOST_REQUIRE_EQUAL(a,b) BOOST_REQUIRE((a)==(b))
#define BOOST_CHECK_EQUAL(a,b) BOOST_REQUIRE_EQUAL(a,b)
#include <algorithm>
#include <array>

int main()
{
  try {
    using namespace profundus;
    using R=validation::Result;
    using D=core_adapter::CandidateDisposition;
    struct Secret {
        std::array<std::uint8_t,32> bytes{};
        ~Secret(){OPENSSL_cleanse(bytes.data(),bytes.size());}
    } secret;
    BOOST_REQUIRE(RAND_priv_bytes(secret.bytes.data(),32)==1);
    const auto chainparams=CChainParams::Main();
    const auto genesis=chainparams->GetConsensus().hashGenesisBlock;
    BOOST_REQUIRE_EQUAL(genesis.GetHex(),"00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538");
    // The native adapter uses uint256 internal byte order. The earlier
    // standalone fixture used display-order hex; neither selects a production wire format.
    tx::Digest chain{},raw{};
    std::copy(genesis.begin(),genesis.end(),chain.begin());
    const auto pair=profundus::wallet::generate(chain,secret.bytes);
    BOOST_REQUIRE(pair.has_value());
    std::array<std::uint8_t,34> fixture{};
    fixture[0]=validation::FIXTURE_MARKER; fixture[1]=32;
    std::copy(pair->public_pair.commitment.begin(),pair->public_pair.commitment.end(),fixture.begin()+2);
    uint256 txid{};
    txid.begin()[0]=9;
    std::copy(txid.begin(),txid.end(),raw.begin());
    const COutPoint point(Txid::FromUint256(txid),0);
    CCoinsView base;
    CCoinsViewCache coins(&base);
    coins.AddCoin(point,Coin{CTxOut{1000,CScript(fixture.begin(),fixture.end())},1,false},false);
    CMutableTransaction spend;
    spend.version=2;
    spend.vin.emplace_back(point);
    spend.vin[0].nSequence=1;
    const std::array<std::uint8_t,1> script{0x51};
    spend.vout.emplace_back(900,CScript(script.begin(),script.end()));
    const std::array inputs{tx::Prevout{raw,0,1000,fixture,1}};
    const std::array outputs{tx::Output{900,script}};
    tx::Digest digest{},bound{};
    BOOST_REQUIRE(tx::transaction_commitment(chain,2,inputs,outputs,0,digest)==tx::Result::ok);
    BOOST_REQUIRE(tx::spending_commitment(digest,0,1,bound)==tx::Result::ok);
    const auto witness=profundus::wallet::sign_candidate(chain,pair->public_pair.commitment,
        bound,secret.bytes,pair->encrypted);
    BOOST_REQUIRE(witness.has_value());
    BOOST_REQUIRE(profundus::wallet::recover_public(chain,pair->public_pair.commitment,secret.bytes,pair->encrypted).has_value());
    auto damaged=pair->encrypted;
    damaged.back()^=1;
    BOOST_REQUIRE(!profundus::wallet::recover_public(chain,pair->public_pair.commitment,secret.bytes,damaged));
    const auto parsed=tx::parse_witness(*witness);
    BOOST_REQUIRE(parsed.has_value());
    for(const auto item:{parsed->classical_key,parsed->pq_key,parsed->classical_signature,parsed->pq_signature})
        spend.vin[0].scriptWitness.stack.emplace_back(item.begin(),item.end());
    core_adapter::CandidateQueue queue(2,1);
    auto check=[&](const CMutableTransaction& item,const uint256& domain,bool active,
                   std::uint64_t limit=5) {
        return core_adapter::CheckCandidate(CTransaction(item),coins,domain,active,
            {0,5,limit},nullptr,nullptr,&queue);
    };
    BOOST_CHECK(check(spend,genesis,true).result==R::protected_inputs_valid);
    BOOST_CHECK(check(spend,genesis,false).result==R::inactive);
    BOOST_CHECK(check(spend,genesis,true,4).result==R::over_budget);
    constexpr uint256 main_genesis{"0000410149e74469ea857100515f786d4bff7fdaf05863ca1b0948cf8f049f9f"};
    BOOST_CHECK(check(spend,main_genesis,true).result==R::invalid_signature_or_key);
    auto corrupt=spend;
    corrupt.vin[0].scriptWitness.stack[3][0]^=1;
    BOOST_CHECK(check(corrupt,genesis,true).result==R::invalid_signature_or_key);
    auto missing=spend;
    missing.vin[0].prevout.n=1;
    const auto unavailable=check(missing,genesis,true);
    BOOST_CHECK(unavailable.result==R::local_error);
    BlockValidationState state;
    BOOST_CHECK(core_adapter::TransportCandidate(unavailable.result,state)==D::defer_local);
    BOOST_CHECK(state.IsError() && !state.IsInvalid());
    core_adapter::CandidateBlockSession session(5,5);
    BOOST_CHECK(session.CheckNext(CTransaction(spend),coins,genesis,true,nullptr,nullptr,&queue).result==R::protected_inputs_valid);
    BOOST_CHECK_EQUAL(session.Used(),5U);
    BOOST_CHECK(session.CheckNext(CTransaction(spend),coins,genesis,true,nullptr,nullptr,&queue).result==R::over_budget);
    BOOST_CHECK(session.Stopped());
    BOOST_CHECK(coins.HaveCoin(point)); // the adapter never consumes the input
    std::cout << "PASS: Numoneta isolated hybrid authorization, domain, budget and key envelope\n";
    return 0;
  } catch(const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << '\n';
    return 1;
  }
}
