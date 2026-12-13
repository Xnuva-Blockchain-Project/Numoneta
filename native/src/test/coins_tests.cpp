// Copyright (c) 2014-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <addresstype.h>
#include <clientversion.h>
#include <coins.h>
#include <numoneta/eligibility_policy.h>
#include <numoneta/restitution_allocation.h>
#include <numoneta/hybrid_history.h>
#include <numoneta/stake_validation.h>
#include <key.h>
#include <consensus/merkle.h>
#include <consensus/consensus.h>
#include <consensus/tx_verify.h>
#include <consensus/validation.h>
#include <streams.h>
#include <test/util/common.h>
#include <test/util/poolresourcetester.h>
#include <test/util/random.h>
#include <test/util/setup_common.h>
#include <txdb.h>
#include <uint256.h>
#include <undo.h>
#include <util/check.h>
#include <util/strencodings.h>

#include <map>
#include <string>
#include <variant>
#include <vector>

#include <boost/test/unit_test.hpp>

using namespace util::hex_literals;

int ApplyTxInUndo(Coin&& undo, CCoinsViewCache& view, const COutPoint& out);
void UpdateCoins(const CTransaction& tx, CCoinsViewCache& inputs, CTxUndo &txundo, int nHeight);
bool UpdateCoinsWithEligibility(const CTransaction& tx, CCoinsViewCache& inputs, CTxUndo& undo, int height);
bool ReplayCoinsWithEligibility(const CTransaction& tx, CCoinsViewCache& inputs, const CTxUndo& undo, int height);

namespace
{
//! equality test
bool operator==(const Coin &a, const Coin &b) {
    // Empty Coin objects are always equal.
    if (a.IsSpent() && b.IsSpent()) return true;
    return a.fCoinBase == b.fCoinBase &&
           a.nHeight == b.nHeight &&
           a.stake_eligible == b.stake_eligible &&
           a.out == b.out;
}

class CCoinsViewTest : public CCoinsView
{
    FastRandomContext& m_rng;
    uint256 hashBestBlock_;
    std::map<COutPoint, Coin> map_;

public:
    CCoinsViewTest(FastRandomContext& rng) : m_rng{rng} {}

    std::optional<Coin> GetCoin(const COutPoint& outpoint) const override
    {
        if (auto it{map_.find(outpoint)}; it != map_.end() && !it->second.IsSpent()) return it->second;
        return std::nullopt;
    }

    uint256 GetBestBlock() const override { return hashBestBlock_; }

    void BatchWrite(CoinsViewCacheCursor& cursor, const uint256& hashBlock) override
    {
        for (auto it{cursor.Begin()}; it != cursor.End(); it = cursor.NextAndMaybeErase(*it)){
            if (it->second.IsDirty()) {
                // Same optimization used in CCoinsViewDB is to only write dirty entries.
                map_[it->first] = it->second.coin;
                if (it->second.coin.IsSpent() && m_rng.randrange(3) == 0) {
                    // Randomly delete empty entries on write.
                    map_.erase(it->first);
                }
            }
        }
        if (!hashBlock.IsNull())
            hashBestBlock_ = hashBlock;
    }
};

class CCoinsViewCacheTest : public CCoinsViewCache
{
public:
    explicit CCoinsViewCacheTest(CCoinsView* _base) : CCoinsViewCache(_base) {}

    void SelfTest(bool sanity_check = true) const
    {
        // Manually recompute the dynamic usage of the whole data, and compare it.
        size_t ret = memusage::DynamicUsage(cacheCoins);
        size_t count = 0;
        for (const auto& entry : cacheCoins) {
            ret += entry.second.coin.DynamicMemoryUsage();
            ++count;
        }
        BOOST_CHECK_EQUAL(GetCacheSize(), count);
        BOOST_CHECK_EQUAL(DynamicMemoryUsage(), ret);
        if (sanity_check) {
            SanityCheck();
        }
    }

    CCoinsMap& map() const { return cacheCoins; }
    CoinsCachePair& sentinel() const { return m_sentinel; }
    size_t& usage() const { return cachedCoinsUsage; }
    size_t& dirty() const { return m_dirty_count; }
};

} // namespace

static const unsigned int NUM_SIMULATION_ITERATIONS = 40000;

struct CacheTest : BasicTestingSetup {
// This is a large randomized insert/remove simulation test on a variable-size
// stack of caches on top of CCoinsViewTest.
//
// It will randomly create/update/delete Coin entries to a tip of caches, with
// txids picked from a limited list of random 256-bit hashes. Occasionally, a
// new tip is added to the stack of caches, or the tip is flushed and removed.
//
// During the process, booleans are kept to make sure that the randomized
// operation hits all branches.
//
// If fake_best_block is true, assign a random uint256 to mock the recording
// of best block on flush. This is necessary when using CCoinsViewDB as the base,
// otherwise we'll hit an assertion in BatchWrite.
//
void SimulationTest(CCoinsView* base, bool fake_best_block)
{
    // Various coverage trackers.
    bool removed_all_caches = false;
    bool reached_4_caches = false;
    bool added_an_entry = false;
    bool added_an_unspendable_entry = false;
    bool removed_an_entry = false;
    bool updated_an_entry = false;
    bool found_an_entry = false;
    bool missed_an_entry = false;
    bool uncached_an_entry = false;
    bool flushed_without_erase = false;

    // A simple map to track what we expect the cache stack to represent.
    std::map<COutPoint, Coin> result;

    // The cache stack.
    std::vector<std::unique_ptr<CCoinsViewCacheTest>> stack; // A stack of CCoinsViewCaches on top.
    stack.push_back(std::make_unique<CCoinsViewCacheTest>(base)); // Start with one cache.

    // Use a limited set of random transaction ids, so we do test overwriting entries.
    std::vector<Txid> txids;
    txids.resize(NUM_SIMULATION_ITERATIONS / 8);
    for (unsigned int i = 0; i < txids.size(); i++) {
        txids[i] = Txid::FromUint256(m_rng.rand256());
    }

    for (unsigned int i = 0; i < NUM_SIMULATION_ITERATIONS; i++) {
        // Do a random modification.
        {
            auto txid = txids[m_rng.randrange(txids.size())]; // txid we're going to modify in this iteration.
            Coin& coin = result[COutPoint(txid, 0)];

            // Determine whether to test HaveCoin before or after Access* (or both). As these functions
            // can influence each other's behaviour by pulling things into the cache, all combinations
            // are tested.
            bool test_havecoin_before = m_rng.randbits(2) == 0;
            bool test_havecoin_after = m_rng.randbits(2) == 0;

            bool result_havecoin = test_havecoin_before ? stack.back()->HaveCoin(COutPoint(txid, 0)) : false;

            // Infrequently, test usage of AccessByTxid instead of AccessCoin - the
            // former just delegates to the latter and returns the first unspent in a txn.
            const Coin& entry = (m_rng.randrange(500) == 0) ?
                AccessByTxid(*stack.back(), txid) : stack.back()->AccessCoin(COutPoint(txid, 0));
            BOOST_CHECK(coin == entry);

            if (test_havecoin_before) {
                BOOST_CHECK(result_havecoin == !entry.IsSpent());
            }

            if (test_havecoin_after) {
                bool ret = stack.back()->HaveCoin(COutPoint(txid, 0));
                BOOST_CHECK(ret == !entry.IsSpent());
            }

            if (m_rng.randrange(5) == 0 || coin.IsSpent()) {
                Coin newcoin;
                newcoin.out.nValue = RandMoney(m_rng);
                newcoin.nHeight = 1;

                // Infrequently test adding unspendable coins.
                if (m_rng.randrange(16) == 0 && coin.IsSpent()) {
                    newcoin.out.scriptPubKey.assign(1 + m_rng.randbits(6), OP_RETURN);
                    BOOST_CHECK(newcoin.out.scriptPubKey.IsUnspendable());
                    added_an_unspendable_entry = true;
                } else {
                    // Random sizes so we can test memory usage accounting
                    newcoin.out.scriptPubKey.assign(m_rng.randbits(6), 0);
                    (coin.IsSpent() ? added_an_entry : updated_an_entry) = true;
                    coin = newcoin;
                }
                if (COutPoint op(txid, 0); !stack.back()->map().contains(op) && !newcoin.out.scriptPubKey.IsUnspendable() && m_rng.randbool()) {
                    stack.back()->EmplaceCoinInternalDANGER(std::move(op), std::move(newcoin));
                } else {
                    stack.back()->AddCoin(op, std::move(newcoin), /*possible_overwrite=*/!coin.IsSpent() || m_rng.randbool());
                }
            } else {
                // Spend the coin.
                removed_an_entry = true;
                coin.Clear();
                BOOST_CHECK(stack.back()->SpendCoin(COutPoint(txid, 0)));
            }
        }

        // Once every 10 iterations, remove a random entry from the cache
        if (m_rng.randrange(10) == 0) {
            COutPoint out(txids[m_rng.rand32() % txids.size()], 0);
            int cacheid = m_rng.rand32() % stack.size();
            stack[cacheid]->Uncache(out);
            uncached_an_entry |= !stack[cacheid]->HaveCoinInCache(out);
        }

        // Once every 1000 iterations and at the end, verify the full cache.
        if (m_rng.randrange(1000) == 1 || i == NUM_SIMULATION_ITERATIONS - 1) {
            for (const auto& entry : result) {
                bool have = stack.back()->HaveCoin(entry.first);
                const Coin& coin = stack.back()->AccessCoin(entry.first);
                BOOST_CHECK(have == !coin.IsSpent());
                BOOST_CHECK(coin == entry.second);
                if (coin.IsSpent()) {
                    missed_an_entry = true;
                } else {
                    BOOST_CHECK(stack.back()->HaveCoinInCache(entry.first));
                    found_an_entry = true;
                }
            }
            for (const auto& test : stack) {
                test->SelfTest();
            }
        }

        if (m_rng.randrange(100) == 0) {
            // Every 100 iterations, flush an intermediate cache
            if (stack.size() > 1 && m_rng.randbool() == 0) {
                unsigned int flushIndex = m_rng.randrange(stack.size() - 1);
                if (fake_best_block) stack[flushIndex]->SetBestBlock(m_rng.rand256());
                bool should_erase = m_rng.randrange(4) < 3;
                should_erase ? stack[flushIndex]->Flush() : stack[flushIndex]->Sync();
                flushed_without_erase |= !should_erase;
            }
        }
        if (m_rng.randrange(100) == 0) {
            // Every 100 iterations, change the cache stack.
            if (stack.size() > 0 && m_rng.randbool() == 0) {
                //Remove the top cache
                if (fake_best_block) stack.back()->SetBestBlock(m_rng.rand256());
                bool should_erase = m_rng.randrange(4) < 3;
                should_erase ? stack.back()->Flush() : stack.back()->Sync();
                flushed_without_erase |= !should_erase;
                stack.pop_back();
            }
            if (stack.size() == 0 || (stack.size() < 4 && m_rng.randbool())) {
                //Add a new cache
                CCoinsView* tip = base;
                if (stack.size() > 0) {
                    tip = stack.back().get();
                } else {
                    removed_all_caches = true;
                }
                stack.push_back(std::make_unique<CCoinsViewCacheTest>(tip));
                if (stack.size() == 4) {
                    reached_4_caches = true;
                }
            }
        }
    }

    // Verify coverage.
    BOOST_CHECK(removed_all_caches);
    BOOST_CHECK(reached_4_caches);
    BOOST_CHECK(added_an_entry);
    BOOST_CHECK(added_an_unspendable_entry);
    BOOST_CHECK(removed_an_entry);
    BOOST_CHECK(updated_an_entry);
    BOOST_CHECK(found_an_entry);
    BOOST_CHECK(missed_an_entry);
    BOOST_CHECK(uncached_an_entry);
    BOOST_CHECK(flushed_without_erase);
}
}; // struct CacheTest

BOOST_FIXTURE_TEST_SUITE(coins_tests_base, BasicTestingSetup)

// Run the above simulation for multiple base types.
BOOST_FIXTURE_TEST_CASE(coins_cache_base_simulation_test, CacheTest)
{
    CCoinsViewTest base{m_rng};
    SimulationTest(&base, false);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_FIXTURE_TEST_SUITE(coins_tests_dbbase, BasicTestingSetup)

BOOST_FIXTURE_TEST_CASE(coins_cache_dbbase_simulation_test, CacheTest)
{
    CCoinsViewDB db_base{{.path = "test", .cache_bytes = 1 << 23, .memory_only = true}, {}};
    SimulationTest(&db_base, true);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_FIXTURE_TEST_SUITE(coins_tests, BasicTestingSetup)

struct UpdateTest : BasicTestingSetup {
// Store of all necessary tx and undo data for next test
typedef std::map<COutPoint, std::tuple<CTransaction,CTxUndo,Coin>> UtxoData;
UtxoData utxoData;

UtxoData::iterator FindRandomFrom(const std::set<COutPoint> &utxoSet) {
    assert(utxoSet.size());
    auto utxoSetIt = utxoSet.lower_bound(COutPoint(Txid::FromUint256(m_rng.rand256()), 0));
    if (utxoSetIt == utxoSet.end()) {
        utxoSetIt = utxoSet.begin();
    }
    auto utxoDataIt = utxoData.find(*utxoSetIt);
    assert(utxoDataIt != utxoData.end());
    return utxoDataIt;
}
}; // struct UpdateTest


// This test is similar to the previous test
// except the emphasis is on testing the functionality of UpdateCoins
// random txs are created and UpdateCoins is used to update the cache stack
// In particular it is tested that spending a duplicate coinbase tx
// has the expected effect (the other duplicate is overwritten at all cache levels)
BOOST_FIXTURE_TEST_CASE(updatecoins_simulation_test, UpdateTest)
{
    SeedRandomForTest(SeedRand::ZEROS);

    bool spent_a_duplicate_coinbase = false;
    // A simple map to track what we expect the cache stack to represent.
    std::map<COutPoint, Coin> result;

    // The cache stack.
    CCoinsViewTest base{m_rng}; // A CCoinsViewTest at the bottom.
    std::vector<std::unique_ptr<CCoinsViewCacheTest>> stack; // A stack of CCoinsViewCaches on top.
    stack.push_back(std::make_unique<CCoinsViewCacheTest>(&base)); // Start with one cache.

    // Track the txids we've used in various sets
    std::set<COutPoint> coinbase_coins;
    std::set<COutPoint> disconnected_coins;
    std::set<COutPoint> duplicate_coins;
    std::set<COutPoint> utxoset;

    for (unsigned int i = 0; i < NUM_SIMULATION_ITERATIONS; i++) {
        uint32_t randiter = m_rng.rand32();

        // 19/20 txs add a new transaction
        if (randiter % 20 < 19) {
            CMutableTransaction tx;
            tx.vin.resize(1);
            tx.vout.resize(1);
            tx.vout[0].nValue = i; //Keep txs unique unless intended to duplicate
            tx.vout[0].scriptPubKey.assign(m_rng.rand32() & 0x3F, 0); // Random sizes so we can test memory usage accounting
            const int height{int(m_rng.rand32() >> 1)};
            Coin old_coin;

            // 2/20 times create a new coinbase
            if (randiter % 20 < 2 || coinbase_coins.size() < 10) {
                // 1/10 of those times create a duplicate coinbase
                if (m_rng.randrange(10) == 0 && coinbase_coins.size()) {
                    auto utxod = FindRandomFrom(coinbase_coins);
                    // Reuse the exact same coinbase
                    tx = CMutableTransaction{std::get<0>(utxod->second)};
                    // shouldn't be available for reconnection if it's been duplicated
                    disconnected_coins.erase(utxod->first);

                    duplicate_coins.insert(utxod->first);
                }
                else {
                    coinbase_coins.insert(COutPoint(tx.GetHash(), 0));
                }
                assert(CTransaction(tx).IsCoinBase());
            }

            // 17/20 times reconnect previous or add a regular tx
            else {

                COutPoint prevout;
                // 1/20 times reconnect a previously disconnected tx
                if (randiter % 20 == 2 && disconnected_coins.size()) {
                    auto utxod = FindRandomFrom(disconnected_coins);
                    tx = CMutableTransaction{std::get<0>(utxod->second)};
                    prevout = tx.vin[0].prevout;
                    if (!CTransaction(tx).IsCoinBase() && !utxoset.contains(prevout)) {
                        disconnected_coins.erase(utxod->first);
                        continue;
                    }

                    // If this tx is already IN the UTXO, then it must be a coinbase, and it must be a duplicate
                    if (utxoset.contains(utxod->first)) {
                        assert(CTransaction(tx).IsCoinBase());
                        assert(duplicate_coins.contains(utxod->first));
                    }
                    disconnected_coins.erase(utxod->first);
                }

                // 16/20 times create a regular tx
                else {
                    auto utxod = FindRandomFrom(utxoset);
                    prevout = utxod->first;

                    // Construct the tx to spend the coins of prevouthash
                    tx.vin[0].prevout = prevout;
                    assert(!CTransaction(tx).IsCoinBase());
                }
                // In this simple test coins only have two states, spent or unspent, save the unspent state to restore
                old_coin = result[prevout];
                // Update the expected result of prevouthash to know these coins are spent
                result[prevout].Clear();

                utxoset.erase(prevout);

                // The test is designed to ensure spending a duplicate coinbase will work properly
                // if that ever happens and not resurrect the previously overwritten coinbase
                if (duplicate_coins.contains(prevout)) {
                    spent_a_duplicate_coinbase = true;
                }

            }
            // Update the expected result to know about the new output coins
            assert(tx.vout.size() == 1);
            const COutPoint outpoint(tx.GetHash(), 0);
            result[outpoint] = Coin{tx.vout[0], height, CTransaction{tx}.IsCoinBase()};

            // Call UpdateCoins on the top cache
            CTxUndo undo;
            UpdateCoins(CTransaction{tx}, *(stack.back()), undo, height);

            // Update the utxo set for future spends
            utxoset.insert(outpoint);

            // Track this tx and undo info to use later
            utxoData.emplace(outpoint, std::make_tuple(tx,undo,old_coin));
        } else if (utxoset.size()) {
            //1/20 times undo a previous transaction
            auto utxod = FindRandomFrom(utxoset);

            CTransaction &tx = std::get<0>(utxod->second);
            CTxUndo &undo = std::get<1>(utxod->second);
            Coin &orig_coin = std::get<2>(utxod->second);

            // Update the expected result
            // Remove new outputs
            result[utxod->first].Clear();
            // If not coinbase restore prevout
            if (!tx.IsCoinBase()) {
                result[tx.vin[0].prevout] = orig_coin;
            }

            // Disconnect the tx from the current UTXO
            // See code in DisconnectBlock
            // remove outputs
            BOOST_CHECK(stack.back()->SpendCoin(utxod->first));
            // restore inputs
            if (!tx.IsCoinBase()) {
                const COutPoint &out = tx.vin[0].prevout;
                Coin coin = undo.vprevout[0];
                ApplyTxInUndo(std::move(coin), *(stack.back()), out);
            }
            // Store as a candidate for reconnection
            disconnected_coins.insert(utxod->first);

            // Update the utxoset
            utxoset.erase(utxod->first);
            if (!tx.IsCoinBase())
                utxoset.insert(tx.vin[0].prevout);
        }

        // Once every 1000 iterations and at the end, verify the full cache.
        if (m_rng.randrange(1000) == 1 || i == NUM_SIMULATION_ITERATIONS - 1) {
            for (const auto& entry : result) {
                bool have = stack.back()->HaveCoin(entry.first);
                const Coin& coin = stack.back()->AccessCoin(entry.first);
                BOOST_CHECK(have == !coin.IsSpent());
                BOOST_CHECK(coin == entry.second);
            }
        }

        // One every 10 iterations, remove a random entry from the cache
        if (utxoset.size() > 1 && m_rng.randrange(30) == 0) {
            stack[m_rng.rand32() % stack.size()]->Uncache(FindRandomFrom(utxoset)->first);
        }
        if (disconnected_coins.size() > 1 && m_rng.randrange(30) == 0) {
            stack[m_rng.rand32() % stack.size()]->Uncache(FindRandomFrom(disconnected_coins)->first);
        }
        if (duplicate_coins.size() > 1 && m_rng.randrange(30) == 0) {
            stack[m_rng.rand32() % stack.size()]->Uncache(FindRandomFrom(duplicate_coins)->first);
        }

        if (m_rng.randrange(100) == 0) {
            // Every 100 iterations, flush an intermediate cache
            if (stack.size() > 1 && m_rng.randbool() == 0) {
                unsigned int flushIndex = m_rng.randrange(stack.size() - 1);
                stack[flushIndex]->Flush();
            }
        }
        if (m_rng.randrange(100) == 0) {
            // Every 100 iterations, change the cache stack.
            if (stack.size() > 0 && m_rng.randbool() == 0) {
                stack.back()->Flush();
                stack.pop_back();
            }
            if (stack.size() == 0 || (stack.size() < 4 && m_rng.randbool())) {
                CCoinsView* tip = &base;
                if (stack.size() > 0) {
                    tip = stack.back().get();
                }
                stack.push_back(std::make_unique<CCoinsViewCacheTest>(tip));
            }
        }
    }

    // Verify coverage.
    BOOST_CHECK(spent_a_duplicate_coinbase);
}

BOOST_AUTO_TEST_CASE(numoneta_mining_reward_fees_first)
{
    const CScript miner = CScript{} << OP_TRUE;
    const CScript dev = CScript{} << OP_2;
    const auto reward = numoneta::candidate::OrdinarySubsidy(
        numoneta::RANDOMX_ACTIVATION_HEIGHT, numoneta::profundus::HISTORICAL, 100);
    BOOST_REQUIRE(reward);
    CMutableTransaction cb;
    cb.vin.resize(1);
    for (const CAmount claim : {105, 95, 55, 10, 5, 0}) {
        cb.vout = {CTxOut{claim, miner}, CTxOut{5, dev}};
        const CTransaction tx{cb};
        const auto eligible = numoneta::candidate::MiningRewardEligibility(tx, *reward, dev, 10);
        BOOST_REQUIRE(eligible);
        BOOST_CHECK_EQUAL((*eligible)[0], std::max<CAmount>(0, claim - 10));
        BOOST_CHECK_EQUAL((*eligible)[1], 0);
        CCoinsView base;
        CCoinsViewCache cache{&base};
        AddCoins(cache, tx, numoneta::RANDOMX_ACTIVATION_HEIGHT, true, *eligible);
        AddCoins(cache, tx, numoneta::RANDOMX_ACTIVATION_HEIGHT, true, *eligible);
        BOOST_CHECK_EQUAL(cache.AccessCoin(COutPoint{tx.GetHash(), 0}).stake_eligible, (*eligible)[0]);
    }
    cb.vout = {CTxOut{4, miner}, CTxOut{5, dev}, CTxOut{51, miner}};
    const auto split = numoneta::candidate::MiningRewardEligibility(CTransaction{cb}, *reward, dev, 10);
    BOOST_REQUIRE(split);
    BOOST_CHECK_EQUAL((*split)[0], 0);
    BOOST_CHECK_EQUAL((*split)[1], 0);
    BOOST_CHECK_EQUAL((*split)[2], 45);
    cb.vout[1].nValue = 4;
    BOOST_CHECK(!numoneta::candidate::MiningRewardEligibility(CTransaction{cb}, *reward, dev, 10));
    cb.vout = {CTxOut{106, miner}, CTxOut{5, dev}};
    BOOST_CHECK(!numoneta::candidate::MiningRewardEligibility(CTransaction{cb}, *reward, dev, 10));
}

BOOST_AUTO_TEST_CASE(numoneta_mining_claim_accounting)
{
    using namespace numoneta::candidate;
    constexpr int height = numoneta::RANDOMX_ACTIVATION_HEIGHT;
    const CScript miner = CScript{} << OP_TRUE;
    const CScript dev = CScript{} << OP_2;
    const CScript burn = CScript{} << OP_RETURN;
    const auto reward = OrdinarySubsidy(height, numoneta::profundus::HISTORICAL, 100);
    BOOST_REQUIRE(reward);
    CMutableTransaction cb;
    cb.vin.resize(1);
    for (const CAmount claim : {105, 95, 55, 10, 5, 0}) {
        cb.vout = {CTxOut{claim, miner}, CTxOut{5, dev}};
        const auto accounting = AccountMiningClaim(CTransaction{cb}, *reward, dev, 10);
        BOOST_REQUIRE(accounting);
        const CAmount subsidy = std::max<CAmount>(0, claim - 10);
        BOOST_CHECK_EQUAL(accounting->public_subsidy, subsidy);
        BOOST_CHECK_EQUAL(accounting->development_subsidy, 5);
        BOOST_CHECK_EQUAL(accounting->claimed_fees, std::min<CAmount>(10, claim));
        BOOST_CHECK_EQUAL(accounting->unclaimed_subsidy, 95 - subsidy);
        BOOST_CHECK_EQUAL(accounting->spendable_new_eligibility, subsidy);
    }
    cb.vout = {CTxOut{15, burn}, CTxOut{5, dev}, CTxOut{40, miner}};
    const CTransaction burned{cb};
    const auto accounting = AccountMiningClaim(burned, *reward, dev, 10);
    BOOST_REQUIRE(accounting);
    BOOST_CHECK_EQUAL(accounting->public_subsidy, 45);
    BOOST_CHECK_EQUAL(accounting->spendable_new_eligibility, 40);
    const auto eligible = MiningRewardEligibility(burned, *reward, dev, 10);
    BOOST_REQUIRE(eligible);
    CCoinsView base;
    CCoinsViewCache cache{&base};
    AddCoins(cache, burned, height, true, *eligible);
    BOOST_CHECK(!cache.HaveCoin(COutPoint{burned.GetHash(), 0}));
    BOOST_CHECK_EQUAL(cache.AccessCoin(COutPoint{burned.GetHash(), 2}).stake_eligible, 40);
    const auto tiny = OrdinarySubsidy(height, numoneta::profundus::HISTORICAL, 19);
    BOOST_REQUIRE(tiny);
    BOOST_REQUIRE_EQUAL(tiny->split.development, 0);
    cb.vout = {CTxOut{10, miner}, CTxOut{19, dev}};
    const auto rounded = AccountMiningClaim(CTransaction{cb}, *tiny, dev, 10);
    BOOST_REQUIRE(rounded);
    BOOST_CHECK_EQUAL(rounded->public_subsidy, 19);
    BOOST_CHECK_EQUAL(rounded->development_subsidy, 0);
    BOOST_CHECK_EQUAL(rounded->spendable_new_eligibility, 19);
    const auto exhausted = OrdinarySubsidy(height, numoneta::profundus::ORDINARY_CAP, 0);
    BOOST_REQUIRE(exhausted);
    cb.vout = {CTxOut{10, miner}};
    const auto fee_only = AccountMiningClaim(CTransaction{cb}, *exhausted, dev, 10);
    BOOST_REQUIRE(fee_only);
    BOOST_CHECK_EQUAL(fee_only->public_subsidy, 0);
    BOOST_CHECK_EQUAL(fee_only->development_subsidy, 0);
    BOOST_CHECK_EQUAL(fee_only->claimed_fees, 10);
    BOOST_CHECK_EQUAL(fee_only->spendable_new_eligibility, 0);
    cb.vout[0].nValue = 11;
    BOOST_CHECK(!AccountMiningClaim(CTransaction{cb}, *exhausted, dev, 10));
}

BOOST_AUTO_TEST_CASE(numoneta_cumulative_mining_issuance)
{
    using namespace numoneta::candidate;
    using namespace numoneta::profundus;
    constexpr int height = numoneta::RANDOMX_ACTIVATION_HEIGHT;
    const CScript miner = CScript{} << OP_TRUE;
    const CScript dev = CScript{} << OP_2;
    const auto first = OrdinarySubsidy(height, HISTORICAL, 100);
    const auto second = OrdinarySubsidy(height + 1, HISTORICAL + 100, 100);
    BOOST_REQUIRE(first);
    BOOST_REQUIRE(second);
    CMutableTransaction cb;
    cb.vin.resize(1);
    cb.vout = {CTxOut{55, miner}, CTxOut{5, dev}};
    const auto partial = AccountMiningClaim(CTransaction{cb}, *first, dev, 10);
    BOOST_REQUIRE(partial);
    const auto parent = AccumulateMiningIssuance(HISTORICAL, *partial, *first);
    BOOST_REQUIRE(parent);
    BOOST_CHECK_EQUAL(*parent, HISTORICAL + 50);
    cb.vout = {CTxOut{105, miner}, CTxOut{5, dev}};
    const auto full = AccountMiningClaim(CTransaction{cb}, *second, dev, 10);
    BOOST_REQUIRE(full);
    const auto next = AccumulateMiningIssuance(*parent, *full, *second);
    BOOST_REQUIRE(next);
    BOOST_CHECK_EQUAL(*next, HISTORICAL + 150);
    // Same parent, different actual claim: never carry a detached branch's
    // issuance total or replenish its scheduled subsidy allowance.
    cb.vout = {CTxOut{5, miner}, CTxOut{5, dev}};
    const auto alternate = AccountMiningClaim(CTransaction{cb}, *second, dev, 10);
    BOOST_REQUIRE(alternate);
    const auto fork = AccumulateMiningIssuance(*parent, *alternate, *second);
    BOOST_REQUIRE(fork);
    BOOST_CHECK_EQUAL(*fork, HISTORICAL + 55);
    BOOST_CHECK(!AccumulateMiningIssuance(HISTORICAL - 1, *partial, *first));
    BOOST_CHECK(!AccumulateMiningIssuance(HISTORICAL + 100, *partial, *first));
    BOOST_CHECK(!AccumulateMiningIssuance(ORDINARY_CAP, *full, *second));
    const auto exhausted = OrdinarySubsidy(height, ORDINARY_CAP, 0);
    BOOST_REQUIRE(exhausted);
    cb.vout = {CTxOut{10, miner}};
    const auto fee_only = AccountMiningClaim(CTransaction{cb}, *exhausted, dev, 10);
    BOOST_REQUIRE(fee_only);
    const auto capped = AccumulateMiningIssuance(ORDINARY_CAP, *fee_only, *exhausted);
    BOOST_REQUIRE(capped);
    BOOST_CHECK_EQUAL(*capped, ORDINARY_CAP);
}

BOOST_AUTO_TEST_CASE(numoneta_reward_fee_reconstruction)
{
    const CScript script = CScript{} << OP_TRUE;
    constexpr int height = numoneta::historical::TIP_HEIGHT + 1;
    CMutableTransaction cb;
    cb.vin.resize(1);
    cb.vout.emplace_back(1000, script);
    CBlock block;
    block.vtx.push_back(MakeTransactionRef(cb));
    CBlockUndo undo;
    BOOST_REQUIRE(numoneta::candidate::FeesFromUndo(block, undo));
    BOOST_CHECK_EQUAL(*numoneta::candidate::FeesFromUndo(block, undo), 0);
    CMutableTransaction spend;
    spend.vin.emplace_back(COutPoint{Txid::FromUint256(uint256{5}), 0});
    spend.vout.emplace_back(800, script);
    block.vtx.push_back(MakeTransactionRef(spend));
    BOOST_CHECK(!numoneta::candidate::FeesFromUndo(block, undo));
    undo.vtxundo.resize(1);
    undo.vtxundo[0].vprevout.emplace_back(CTxOut{1000, script}, height, false);
    undo.vtxundo[0].vprevout[0].stake_eligible = 700;
    BOOST_REQUIRE(numoneta::candidate::FeesFromUndo(block, undo));
    BOOST_CHECK_EQUAL(*numoneta::candidate::FeesFromUndo(block, undo), 200);
    DataStream bytes{};
    bytes << undo;
    CBlockUndo recovered;
    bytes >> recovered;
    BOOST_REQUIRE(numoneta::candidate::FeesFromUndo(block, recovered));
    BOOST_CHECK_EQUAL(*numoneta::candidate::FeesFromUndo(block, recovered), 200);
    recovered.vtxundo[0].vprevout[0].stake_eligible = 0;
    recovered.vtxundo[0].vprevout[0].out.nValue = 799;
    BOOST_CHECK(!numoneta::candidate::FeesFromUndo(block, recovered));
    recovered.vtxundo[0].vprevout.clear();
    BOOST_CHECK(!numoneta::candidate::FeesFromUndo(block, recovered));
}

BOOST_AUTO_TEST_CASE(numoneta_forward_maturity)
{
    constexpr int h=numoneta::historical::TIP_HEIGHT;
    BOOST_CHECK_EQUAL(numoneta::CoinbaseMaturityForOrigin(true,h),20);
    BOOST_CHECK_EQUAL(numoneta::CoinbaseMaturityForOrigin(true,h+1),256);
    BOOST_CHECK_EQUAL(numoneta::CoinbaseMaturityForOrigin(false,h+1),20);
    const CScript script=CScript{} << OP_TRUE;
    const COutPoint point{Txid::FromUint256(uint256{17}),0};
    CCoinsView base;
    CCoinsViewCache coins{&base};
    coins.AddCoin(point,Coin{CTxOut{1000,script},h+1,true},false);
    CMutableTransaction spend;
    spend.vin.emplace_back(point);
    spend.vout.emplace_back(900,script);
    const CTransaction tx{spend};
    CAmount fee=0;
    TxValidationState immature;
    BOOST_CHECK(!Consensus::CheckTxInputs(tx,immature,coins,h+256,fee,MAX_MONEY,true));
    BOOST_CHECK_EQUAL(immature.GetRejectReason(),"bad-txns-premature-spend-of-coinbase");
    TxValidationState mature;
    BOOST_CHECK(Consensus::CheckTxInputs(tx,mature,coins,h+257,fee,MAX_MONEY,true));
    BOOST_CHECK_EQUAL(fee,100);
    TxValidationState legacy;
    BOOST_CHECK(Consensus::CheckTxInputs(tx,legacy,coins,h+21,fee,MAX_MONEY,false));
}

BOOST_AUTO_TEST_CASE(numoneta_selected_policy)
{
    using namespace numoneta::candidate;
    using namespace numoneta::profundus;
    BOOST_CHECK_EQUAL(*ScheduledForwardGross(1),670555235);
    BOOST_CHECK_EQUAL(*ScheduledForwardGross(EMISSION_BLOCKS),FUTURE);
    BOOST_CHECK_EQUAL(*ScheduledForwardGross(EMISSION_BLOCKS+1),FUTURE);
    BOOST_CHECK(!ScheduledForwardGross(-1));
    for (int i=1;i<=6;++i) {
        const auto at=i*EMISSION_PHASE_BLOCKS;
        BOOST_CHECK(*ScheduledForwardGross(at)>*ScheduledForwardGross(at-1));
        const auto c=ForwardCategoryCeilings(at);
        BOOST_REQUIRE(c);
        BOOST_CHECK_EQUAL(c->work+c->stake+c->development,*ScheduledForwardGross(at));
        BOOST_CHECK_EQUAL(c->development,*ScheduledForwardGross(at)/20);
    }
    const auto first=ForwardCategoryCeilings(1);
    BOOST_REQUIRE(first);
    BOOST_CHECK(!ForwardClaimWithinCeilings(1,false,{},first->work+1,0));
    // Development is 5% of actual gross issuance, rounded down to an atom.
    BOOST_CHECK(ForwardClaimWithinCeilings(1,false,{},95,5)); // gross 100
    BOOST_CHECK(ForwardClaimWithinCeilings(1,false,{},95,4)); // gross 99
    BOOST_CHECK(!ForwardClaimWithinCeilings(1,false,{},96,4)); // gross 100: underpayment
    BOOST_CHECK(!ForwardClaimWithinCeilings(1,false,{},95,3)); // gross 98: underpayment
    BOOST_CHECK(!ForwardClaimWithinCeilings(1,false,{},94,6)); // gross 100: overpayment
    BOOST_CHECK(ForwardClaimWithinCeilings(1,false,{},19,0)); // gross 19
    BOOST_CHECK(!ForwardClaimWithinCeilings(1,false,{},20,0)); // gross 20
    BOOST_CHECK(!ForwardClaimWithinCeilings(EMISSION_BLOCKS+1,false,{},95,5));
    const uint256 a{1},b{2},c{3};
    const std::map<uint256,CAmount> claims{{a,10},{b,10},{c,10}};
    const auto enough=AllocateRestitutionManifest(claims,30);
    BOOST_REQUIRE(enough);
    BOOST_CHECK(*enough==claims);
    const auto apportioned=AllocateRestitutionManifest(claims,10);
    BOOST_REQUIRE(apportioned);
    BOOST_CHECK_EQUAL(apportioned->at(a),4);
    BOOST_CHECK_EQUAL(apportioned->at(b),3);
    BOOST_CHECK_EQUAL(apportioned->at(c),3);
    BOOST_CHECK(!AllocateRestitutionManifest({{uint256{},1}},10));
    BOOST_CHECK(!AllocateRestitutionManifest({{a,-1}},10));
}

BOOST_AUTO_TEST_CASE(numoneta_native_coinstake_input_boundary)
{
    using namespace numoneta::candidate;
    constexpr int h=numoneta::RANDOMX_ACTIVATION_HEIGHT;
    const CScript script=CScript{} << OP_TRUE;
    const CScript marker=CScript{} << OP_RETURN;
    const COutPoint point{Txid::FromUint256(uint256{22}),0};
    CCoinsView base;
    CCoinsViewCache coins{&base};
    Coin principal{CTxOut{200000000,script},h,true};
    principal.stake_eligible=100000000;
    coins.AddCoin(point,Coin{principal},false);
    CMutableTransaction stake;
    stake.vin.emplace_back(point);
    stake.vout={CTxOut{0,marker},principal.out,CTxOut{100,script}};
    const CTransaction tx{stake};
    const StakeKernelPolicy policy{uint256{1},100000000,512,15};
    TxValidationState early;
    BOOST_CHECK(!CheckNativeCoinstakeInputs(tx,coins,h+511,MAX_MONEY,policy,early));
    TxValidationState mature;
    BOOST_CHECK(CheckNativeCoinstakeInputs(tx,coins,h+512,MAX_MONEY,policy,mature));
    // Ordinary native/mempool admission still rejects value creation.
    TxValidationState ordinary;
    CAmount fee=0;
    BOOST_CHECK(!Consensus::CheckTxInputs(tx,ordinary,coins,h+512,fee,MAX_MONEY,true));
    BOOST_CHECK_EQUAL(ordinary.GetRejectReason(),"bad-txns-in-belowout");
    stake.vout[1].nValue-=1;
    TxValidationState wrong;
    BOOST_CHECK(!CheckNativeCoinstakeInputs(CTransaction{stake},coins,h+512,MAX_MONEY,policy,wrong));
}

BOOST_AUTO_TEST_CASE(numoneta_proof_issuance_ledger)
{
    using namespace numoneta::candidate;
    using namespace numoneta::profundus;
    HybridHistory anchor;
    anchor.block=uint256{numoneta::historical::TIP};
    anchor.work_anchor=anchor.block;
    anchor.modifier=uint256{7};
    anchor.height=numoneta::historical::TIP_HEIGHT;
    anchor.proven_work=arith_uint256{100};
    anchor.ordinary_issued=HISTORICAL;
    anchor.issued_categories=EmissionCeilings{};
    HybridRecord parent{2,uint256{},anchor};
    BOOST_REQUIRE(parent.WellFormed());
    const auto max=MaxForwardProofClaim(1,false,{});
    BOOST_REQUIRE(max);
    BOOST_CHECK(*max<*ScheduledForwardGross(1));
    const CAmount dev=*max/20,pub=*max-dev;
    CBlockHeader work;
    work.hashPrevBlock=anchor.block;
    work.nVersion=1;
    work.nBits=0x1f07ffff;
    work.nTime=1000;
    const auto next=AdvanceVerifiedHistory(anchor,work,work.nBits,std::nullopt,HISTORICAL+*max,std::pair{pub,dev});
    BOOST_REQUIRE(next);
    HybridRecord current{2,anchor.block,*next};
    BOOST_REQUIRE(current.Follows(parent));
    BOOST_CHECK_EQUAL(next->issued_categories->work,pub);
    BOOST_CHECK_EQUAL(next->issued_categories->development,dev);
    BOOST_CHECK(!AdvanceVerifiedHistory(anchor,work,work.nBits,std::nullopt,HISTORICAL+*max+20,
        std::pair{pub+19,dev+1}));
    auto wrong=current;
    ++wrong.history.issued_categories->stake;
    BOOST_CHECK(!wrong.WellFormed());
    DataStream bytes{};
    bytes<<current;
    HybridRecord restored;
    bytes>>restored;
    BOOST_CHECK(restored==current);
    BOOST_CHECK(restored.Follows(parent));
}

BOOST_AUTO_TEST_CASE(numoneta_native_restitution)
{
    using namespace numoneta::candidate;
    using namespace numoneta::profundus;
    Consensus::Params params{};
    params.numoneta_historical=true;
    params.numoneta_forward=true;
    params.hashGenesisBlock=uint256{numoneta::historical::GENESIS};
    params.numoneta_restitution_height=numoneta::historical::TIP_HEIGHT+1;
    CKey key;
    key.MakeNewKey(true);
    const auto pub=key.GetPubKey();
    const uint256 id{42};
    const CScript recipient=CScript()<<std::vector<unsigned char>(pub.begin(),pub.end())<<OP_CHECKSIG;
    auto& entry=params.numoneta_restitution_manifest[id];
    entry.amount=100000000;
    entry.recipient_script.assign(recipient.begin(),recipient.end());
    entry.claimant_pubkey.assign(pub.begin(),pub.end());
    std::vector<unsigned char> sig;
    BOOST_REQUIRE(key.Sign(RestitutionDigest(params.hashGenesisBlock,id,entry),sig));
    CMutableTransaction cb;
    cb.vin.resize(1);
    cb.vin[0].prevout.SetNull();
    cb.vin[0].scriptSig=CScript()<<params.numoneta_restitution_height<<OP_0;
    cb.vout.emplace_back(0,CScript()<<OP_RETURN);
    cb.vout.emplace_back(0,CScript()<<OP_RETURN);
    cb.vout.emplace_back(0,CScript()<<OP_RETURN<<HRR_TAG<<std::vector<unsigned char>(id.begin(),id.end())<<sig);
    cb.vout.emplace_back(entry.amount,recipient);
    CBlock work;
    work.nVersion=1;
    work.nTime=1000;
    work.nBits=0x1f07ffff;
    work.hashPrevBlock=uint256{numoneta::historical::TIP};
    work.vtx.push_back(MakeTransactionRef(cb));
    work.hashMerkleRoot=BlockMerkleRoot(work);
    const auto plan=ParseRestitutionCoinbase(work,params.numoneta_restitution_height,params);
    BOOST_REQUIRE(plan);
    BOOST_CHECK_EQUAL(plan->paid,entry.amount);
    BOOST_CHECK_EQUAL(plan->ordinary->vout[3].nValue,0);
    auto inactive=params;
    ++inactive.numoneta_restitution_height;
    BOOST_CHECK(!ParseRestitutionCoinbase(work,params.numoneta_restitution_height,inactive));
    auto absent=params;
    absent.numoneta_restitution_manifest.clear();
    BOOST_CHECK(!ParseRestitutionCoinbase(work,params.numoneta_restitution_height,absent));
    auto wrong=cb;
    ++wrong.vout[3].nValue;
    CBlock mutated=work;
    mutated.vtx[0]=MakeTransactionRef(wrong);
    BOOST_CHECK(!ParseRestitutionCoinbase(mutated,params.numoneta_restitution_height,params));
    HybridHistory anchor;
    anchor.block=work.hashPrevBlock;
    anchor.work_anchor=anchor.block;
    anchor.modifier=uint256{7};
    anchor.height=numoneta::historical::TIP_HEIGHT;
    anchor.proven_work=arith_uint256{100};
    anchor.ordinary_issued=HISTORICAL;
    anchor.issued_categories=EmissionCeilings{};
    anchor.restitution=RestitutionLedger{};
    HybridRecord parent{3,uint256{},anchor};
    CCoinsView base;
    CCoinsViewCache view{&base};
    BOOST_REQUIRE(view.StageHybrid(parent));
    view.SetBestBlock(anchor.block);
    const auto candidate=BuildRestitutionCandidate(params,params.numoneta_restitution_height,id,sig,parent,view);
    BOOST_REQUIRE(candidate);
    BOOST_REQUIRE_EQUAL(candidate->outputs.size(),2U);
    BOOST_CHECK(candidate->outputs[0]==cb.vout[2]);
    BOOST_CHECK(candidate->outputs[1]==cb.vout[3]);
    auto bad_sig=sig;
    bad_sig.back()^=1;
    BOOST_CHECK(!BuildRestitutionCandidate(params,params.numoneta_restitution_height,id,bad_sig,parent,view));
    auto next=AdvanceVerifiedHistory(anchor,work,work.nBits,std::nullopt,HISTORICAL,std::pair<CAmount,CAmount>{0,0});
    BOOST_REQUIRE(next);
    BOOST_REQUIRE(ApplyRestitution(*next,parent,*plan,view,params));
    HybridRecord redeemed{3,anchor.block,*next};
    BOOST_REQUIRE(redeemed.Follows(parent));
    BOOST_REQUIRE(view.StageHybrid(redeemed));
    view.SetBestBlock(redeemed.history.block);
    BOOST_CHECK(!BuildRestitutionCandidate(params,params.numoneta_restitution_height+1,id,sig,redeemed,view));
    BOOST_CHECK_EQUAL(redeemed.history.restitution->issued,entry.amount);
    BOOST_CHECK_EQUAL(redeemed.history.ordinary_issued,HISTORICAL);
    CBlock second=work;
    second.hashPrevBlock=work.GetHash();
    ++second.nTime;
    auto next2=AdvanceVerifiedHistory(redeemed.history,second,second.nBits,std::nullopt,HISTORICAL,std::pair<CAmount,CAmount>{0,0});
    BOOST_REQUIRE(next2);
    BOOST_CHECK(!ApplyRestitution(*next2,redeemed,*plan,view,params));
    // Re-selecting the historical parent on a competing branch restores
    // the entitlement without deleting the other branch's immutable record.
    CBlock competing=work;
    ++competing.nTime;
    auto other=AdvanceVerifiedHistory(anchor,competing,competing.nBits,std::nullopt,HISTORICAL,std::pair<CAmount,CAmount>{0,0});
    BOOST_REQUIRE(other);
    BOOST_CHECK(ApplyRestitution(*other,parent,*plan,view,params));
    DataStream serialized{};
    serialized<<redeemed;
    HybridRecord restored;
    serialized>>restored;
    BOOST_CHECK(restored==redeemed);
    BOOST_CHECK(restored.Follows(parent));
}

BOOST_AUTO_TEST_CASE(numoneta_hybrid_recovery_accounting)
{
    using namespace numoneta::candidate;
    constexpr int h = numoneta::historical::TIP_HEIGHT;
    const CScript principal_script = CScript{} << OP_TRUE;
    const CScript dev = CScript{} << OP_FALSE << OP_DROP << OP_TRUE;
    const CScript marker = CScript{} << OP_RETURN;
    HybridHistory anchor;
    anchor.block = uint256{numoneta::historical::TIP};
    anchor.work_anchor = anchor.block;
    anchor.modifier = uint256{7};
    anchor.height = h;
    anchor.proven_work = arith_uint256{100};
    anchor.ordinary_issued = numoneta::profundus::HISTORICAL;
    HybridRecord previous{1, uint256{}, anchor};
    BOOST_REQUIRE(previous.WellFormed());

    CMutableTransaction cb;
    cb.vin.resize(1);
    cb.vout = {CTxOut{95, principal_script}, CTxOut{5, dev}};
    CBlock work;
    work.nVersion = 1;
    work.nBits = 0x1f07ffff;
    work.nTime = 1000;
    work.hashPrevBlock = anchor.block;
    work.vtx = {MakeTransactionRef(cb)};
    work.hashMerkleRoot = BlockMerkleRoot(work);
    const auto work_reward = OrdinarySubsidy(h+1, anchor.ordinary_issued, 100);
    BOOST_REQUIRE(work_reward);
    const auto work_history = AdvanceVerifiedHistory(anchor, work, work.nBits, std::nullopt,
        anchor.ordinary_issued+100);
    BOOST_REQUIRE(work_history);
    HybridRecord work_record{1, anchor.block, *work_history};
    BOOST_REQUIRE(work_record.Follows(previous));
    CBlockUndo work_undo;
    const auto work_outputs = ReconstructHybridEligibility(work, work_undo, previous, work_record, *work_reward, dev);
    BOOST_REQUIRE(work_outputs);
    BOOST_CHECK_EQUAL((*work_outputs)[0][0], 95);
    BOOST_CHECK_EQUAL((*work_outputs)[0][1], 0);

    CMutableTransaction stake_cb;
    stake_cb.vin.resize(1);
    stake_cb.vout = {CTxOut{0, marker}};
    const COutPoint point{work.vtx[0]->GetHash(), 0};
    CMutableTransaction stake_tx;
    stake_tx.vin.emplace_back(point);
    stake_tx.vout = {CTxOut{0, marker}, CTxOut{95, principal_script},
        CTxOut{95, principal_script}, CTxOut{5, dev}};
    CBlock stake;
    stake.nVersion = static_cast<int32_t>(STAKE_VERSION_BIT);
    stake.nBits = 0x1f07ffff;
    stake.nTime = 1120;
    stake.hashPrevBlock = work.GetHash();
    stake.vtx = {MakeTransactionRef(stake_cb), MakeTransactionRef(stake_tx)};
    stake.stake_signature = "already-authenticated fixture";
    stake.hashMerkleRoot = BlockMerkleRoot(stake);
    CBlockUndo stake_undo;
    stake_undo.vtxundo.resize(1);
    stake_undo.vtxundo[0].vprevout.emplace_back(CTxOut{95, principal_script}, h+1, true);
    stake_undo.vtxundo[0].vprevout[0].stake_eligible = 95;
    const auto stake_reward = OrdinarySubsidy(h+2, work_history->ordinary_issued, 100);
    BOOST_REQUIRE(stake_reward);
    const auto stake_history = AdvanceVerifiedHistory(*work_history, stake, stake.nBits, point,
        work_history->ordinary_issued+100);
    BOOST_REQUIRE(stake_history);
    HybridRecord stake_record{1, work.GetHash(), *stake_history};
    const auto stake_outputs = ReconstructHybridEligibility(stake, stake_undo, work_record, stake_record, *stake_reward, dev);
    BOOST_REQUIRE(stake_outputs);
    BOOST_CHECK(stake_record.history.proven_work == work_record.history.proven_work);
    BOOST_CHECK_EQUAL((*stake_outputs)[1][1], 95);
    BOOST_CHECK_EQUAL((*stake_outputs)[1][2], 95);
    BOOST_CHECK_EQUAL((*stake_outputs)[1][3], 0);
    BOOST_CHECK(!FeesFromUndo(stake, stake_undo)); // coinstake is not an ordinary fee-paying tx
    BOOST_REQUIRE(FeesFromUndo(stake, stake_undo, 2));
    BOOST_CHECK_EQUAL(*FeesFromUndo(stake, stake_undo, 2), 0);
    auto wrong = stake_record;
    ++wrong.history.ordinary_issued;
    BOOST_CHECK(!ReconstructHybridEligibility(stake, stake_undo, work_record, wrong, *stake_reward, dev));
    stake_undo.vtxundo[0].vprevout[0].stake_eligible = 0;
    BOOST_CHECK(!ReconstructHybridEligibility(stake, stake_undo, work_record, stake_record, *stake_reward, dev));
}

BOOST_AUTO_TEST_CASE(numoneta_stake_transfer_recovery)
{
    constexpr int boundary = numoneta::historical::TIP_HEIGHT;
    const COutPoint eligible_input{Txid::FromUint256(uint256{3}), 0};
    const COutPoint historical_input{Txid::FromUint256(uint256{4}), 0};
    const CScript script = CScript{} << OP_TRUE;
    Coin eligible{CTxOut{1000, script}, boundary + 1, false};
    eligible.stake_eligible = 700;
    Coin historical{CTxOut{400, script}, boundary, false};

    CMutableTransaction mutable_tx;
    mutable_tx.vin.emplace_back(eligible_input);
    mutable_tx.vin.emplace_back(historical_input);
    mutable_tx.vout.emplace_back(500, script);
    mutable_tx.vout.emplace_back(800, script);
    const CTransaction tx{mutable_tx};
    const COutPoint first{tx.GetHash(), 0};
    const COutPoint second{tx.GetHash(), 1};
    CCoinsView base;
    CCoinsViewCache live{&base};
    live.AddCoin(eligible_input, Coin{eligible}, false);
    live.AddCoin(historical_input, Coin{historical}, false);
    CTxUndo undo;
    BOOST_REQUIRE(UpdateCoinsWithEligibility(tx, live, undo, boundary + 2));
    BOOST_CHECK(!live.HaveCoin(eligible_input));
    BOOST_CHECK(!live.HaveCoin(historical_input));
    BOOST_CHECK_EQUAL(live.AccessCoin(first).stake_eligible, 500);
    BOOST_CHECK_EQUAL(live.AccessCoin(second).stake_eligible, 200);

    DataStream bytes{};
    bytes << undo;
    CTxUndo restored;
    bytes >> restored;
    BOOST_REQUIRE_EQUAL(restored.vprevout.size(), 2U);
    BOOST_CHECK_EQUAL(restored.vprevout[0].stake_eligible, 700);
    BOOST_CHECK_EQUAL(restored.vprevout[1].stake_eligible, 0);

    // Simulate an interrupted batch: the first input has already been spent
    // and a stale version of the first output is present.
    CCoinsViewCache recovered{&base};
    recovered.AddCoin(historical_input, Coin{historical}, false);
    recovered.AddCoin(first, Coin{tx.vout[0], boundary + 2, false}, false);
    BOOST_REQUIRE(ReplayCoinsWithEligibility(tx, recovered, restored, boundary + 2));
    BOOST_CHECK(!recovered.HaveCoin(eligible_input));
    BOOST_CHECK(!recovered.HaveCoin(historical_input));
    BOOST_CHECK(recovered.AccessCoin(first) == live.AccessCoin(first));
    BOOST_CHECK(recovered.AccessCoin(second) == live.AccessCoin(second));
    // Reapplying the recovery is idempotent.
    BOOST_REQUIRE(ReplayCoinsWithEligibility(tx, recovered, restored, boundary + 2));
    BOOST_CHECK(recovered.AccessCoin(first) == live.AccessCoin(first));
    BOOST_CHECK(recovered.AccessCoin(second) == live.AccessCoin(second));

    CTxUndo incomplete;
    BOOST_CHECK(!ReplayCoinsWithEligibility(tx, recovered, incomplete, boundary + 2));
    BOOST_CHECK(!ReplayCoinsWithEligibility(tx, recovered, restored, boundary));
    BOOST_CHECK(recovered.AccessCoin(first) == live.AccessCoin(first));
    BOOST_CHECK(recovered.AccessCoin(second) == live.AccessCoin(second));
}

BOOST_AUTO_TEST_CASE(numoneta_stake_eligibility_persistence)
{
    // Existing historical coin encoding is preserved byte-for-byte.
    Coin legacy;
    SpanReader{"97f23c835800816115944e077fe7c803cfa57f29b36bf87c1d35"_hex} >> legacy;
    BOOST_CHECK_EQUAL(legacy.stake_eligible, 0);
    DataStream legacy_bytes{};
    legacy_bytes << legacy;
    BOOST_CHECK_EQUAL(HexStr(legacy_bytes), "97f23c835800816115944e077fe7c803cfa57f29b36bf87c1d35");

    Coin forward{CTxOut{1000, CScript{} << OP_TRUE},
        numoneta::historical::TIP_HEIGHT + 1, false};
    forward.stake_eligible = 700;
    BOOST_REQUIRE(forward.ValidStakeEligibility());
    DataStream encoded{};
    encoded << forward;
    Coin decoded;
    encoded >> decoded;
    BOOST_CHECK(encoded.empty());
    BOOST_CHECK(decoded == forward);

    CTxUndo undo;
    undo.vprevout = {legacy, forward};
    DataStream undo_bytes{};
    undo_bytes << undo;
    CTxUndo restored;
    undo_bytes >> restored;
    BOOST_REQUIRE_EQUAL(restored.vprevout.size(), 2U);
    BOOST_CHECK(restored.vprevout[0] == legacy);
    BOOST_CHECK(restored.vprevout[1] == forward);
    BOOST_CHECK(undo_bytes.empty());

    // Reject metadata that exceeds its output or attaches to historical value.
    Coin invalid = forward;
    invalid.stake_eligible = 1001;
    BOOST_CHECK(!invalid.ValidStakeEligibility());
    DataStream invalid_bytes{};
    BOOST_CHECK_THROW(invalid_bytes << invalid, std::ios_base::failure);
    invalid = legacy;
    invalid.nHeight = numoneta::historical::TIP_HEIGHT;
    invalid.stake_eligible = 1;
    BOOST_CHECK(!invalid.ValidStakeEligibility());
    BOOST_CHECK_THROW(invalid_bytes << invalid, std::ios_base::failure);

    // Use the actual LevelDB coins database, not a separate provenance store.
    const auto path = m_args.GetDataDirBase() / "numoneta-stake-provenance";
    const COutPoint key{Txid::FromUint256(uint256{1}), 0};
    const uint256 best{2};
    {
        CCoinsViewDB db{{.path = path, .cache_bytes = 1 << 20, .wipe_data = true}, {}};
        CCoinsViewCache cache{&db};
        cache.AddCoin(key, Coin{forward}, false);
        cache.SetBestBlock(best);
        cache.Flush();
    }
    {
        CCoinsViewDB db{{.path = path, .cache_bytes = 1 << 20}, {}};
        CCoinsViewCache cache{&db};
        const auto persisted = cache.GetCoin(key);
        BOOST_REQUIRE(persisted);
        BOOST_CHECK(*persisted == forward);
        Coin spent;
        BOOST_REQUIRE(cache.SpendCoin(key, &spent));
        BOOST_CHECK(spent == forward);
        BOOST_CHECK(!cache.HaveCoin(key));
        // The same native restore path used by block disconnect.
        ApplyTxInUndo(std::move(restored.vprevout[1]), cache, key);
        BOOST_CHECK(cache.AccessCoin(key) == forward);
        cache.SetBestBlock(best);
        cache.Flush();
    }
    {
        CCoinsViewDB db{{.path = path, .cache_bytes = 1 << 20}, {}};
        const auto persisted = db.GetCoin(key);
        BOOST_REQUIRE(persisted);
        BOOST_CHECK(*persisted == forward);
    }
}

BOOST_AUTO_TEST_CASE(ccoins_serialization)
{
    // Good example
    Coin cc1;
    SpanReader{"97f23c835800816115944e077fe7c803cfa57f29b36bf87c1d35"_hex} >> cc1;
    BOOST_CHECK_EQUAL(cc1.fCoinBase, false);
    BOOST_CHECK_EQUAL(cc1.nHeight, 203998U);
    BOOST_CHECK_EQUAL(cc1.out.nValue, CAmount{60000000000});
    BOOST_CHECK_EQUAL(HexStr(cc1.out.scriptPubKey), HexStr(GetScriptForDestination(PKHash(uint160("816115944e077fe7c803cfa57f29b36bf87c1d35"_hex_u8)))));

    // Good example
    Coin cc2;
    SpanReader{"8ddf77bbd123008c988f1a4a4de2161e0f50aac7f17e7f9555caa4"_hex} >> cc2;
    BOOST_CHECK_EQUAL(cc2.fCoinBase, true);
    BOOST_CHECK_EQUAL(cc2.nHeight, 120891U);
    BOOST_CHECK_EQUAL(cc2.out.nValue, 110397);
    BOOST_CHECK_EQUAL(HexStr(cc2.out.scriptPubKey), HexStr(GetScriptForDestination(PKHash(uint160("8c988f1a4a4de2161e0f50aac7f17e7f9555caa4"_hex_u8)))));

    // Smallest possible example
    Coin cc3;
    SpanReader{"000006"_hex} >> cc3;
    BOOST_CHECK_EQUAL(cc3.fCoinBase, false);
    BOOST_CHECK_EQUAL(cc3.nHeight, 0U);
    BOOST_CHECK_EQUAL(cc3.out.nValue, 0);
    BOOST_CHECK_EQUAL(cc3.out.scriptPubKey.size(), 0U);

    // scriptPubKey that ends beyond the end of the stream
    try {
        Coin cc4;
        SpanReader{"000007"_hex} >> cc4;
        BOOST_CHECK_MESSAGE(false, "We should have thrown");
    } catch (const std::ios_base::failure&) {
    }

    // Very large scriptPubKey (3*10^9 bytes) past the end of the stream
    DataStream tmp{};
    uint64_t x = 3000000000ULL;
    tmp << VARINT(x);
    BOOST_CHECK_EQUAL(HexStr(tmp), "8a95c0bb00");
    try {
        Coin cc5;
        SpanReader{"00008a95c0bb00"_hex} >> cc5;
        BOOST_CHECK_MESSAGE(false, "We should have thrown");
    } catch (const std::ios_base::failure&) {
    }
}

const static COutPoint OUTPOINT;
constexpr CAmount SPENT {-1};
constexpr CAmount ABSENT{-2};
constexpr CAmount VALUE1{100};
constexpr CAmount VALUE2{200};
constexpr CAmount VALUE3{300};

struct CoinEntry {
    enum class State { CLEAN, DIRTY, FRESH, DIRTY_FRESH };

    const CAmount value;
    const State state;

    constexpr CoinEntry(const CAmount v, const State s) : value{v}, state{s} {}

    bool operator==(const CoinEntry& o) const = default;
    friend std::ostream& operator<<(std::ostream& os, const CoinEntry& e) { return os << e.value << ", " << e.state; }

    constexpr bool IsDirtyFresh() const { return state == State::DIRTY_FRESH; }
    constexpr bool IsDirty() const { return state == State::DIRTY || IsDirtyFresh(); }
    constexpr bool IsFresh() const { return state == State::FRESH || IsDirtyFresh(); }

    static constexpr State ToState(const bool is_dirty, const bool is_fresh) {
        if (is_dirty && is_fresh) return State::DIRTY_FRESH;
        if (is_dirty) return State::DIRTY;
        if (is_fresh) return State::FRESH;
        return State::CLEAN;
    }
};

using MaybeCoin   = std::optional<CoinEntry>;
using CoinOrError = std::variant<MaybeCoin, std::string>;

constexpr MaybeCoin MISSING           {std::nullopt};
constexpr MaybeCoin SPENT_DIRTY       {{SPENT,  CoinEntry::State::DIRTY}};
constexpr MaybeCoin SPENT_DIRTY_FRESH {{SPENT,  CoinEntry::State::DIRTY_FRESH}};
constexpr MaybeCoin SPENT_FRESH       {{SPENT,  CoinEntry::State::FRESH}};
constexpr MaybeCoin SPENT_CLEAN       {{SPENT,  CoinEntry::State::CLEAN}};
constexpr MaybeCoin VALUE1_DIRTY      {{VALUE1, CoinEntry::State::DIRTY}};
constexpr MaybeCoin VALUE1_DIRTY_FRESH{{VALUE1, CoinEntry::State::DIRTY_FRESH}};
constexpr MaybeCoin VALUE1_FRESH      {{VALUE1, CoinEntry::State::FRESH}};
constexpr MaybeCoin VALUE1_CLEAN      {{VALUE1, CoinEntry::State::CLEAN}};
constexpr MaybeCoin VALUE2_DIRTY      {{VALUE2, CoinEntry::State::DIRTY}};
constexpr MaybeCoin VALUE2_DIRTY_FRESH{{VALUE2, CoinEntry::State::DIRTY_FRESH}};
constexpr MaybeCoin VALUE2_FRESH      {{VALUE2, CoinEntry::State::FRESH}};
constexpr MaybeCoin VALUE2_CLEAN      {{VALUE2, CoinEntry::State::CLEAN}};
constexpr MaybeCoin VALUE3_DIRTY      {{VALUE3, CoinEntry::State::DIRTY}};
constexpr MaybeCoin VALUE3_DIRTY_FRESH{{VALUE3, CoinEntry::State::DIRTY_FRESH}};

constexpr auto EX_OVERWRITE_UNSPENT{"Attempted to overwrite an unspent coin (when possible_overwrite is false)"};
constexpr auto EX_FRESH_MISAPPLIED {"FRESH flag misapplied to coin that exists in parent cache"};

static void SetCoinsValue(const CAmount value, Coin& coin)
{
    assert(value != ABSENT);
    coin.Clear();
    assert(coin.IsSpent());
    if (value != SPENT) {
        coin.out.nValue = value;
        coin.nHeight = 1;
        assert(!coin.IsSpent());
    }
}

static size_t InsertCoinsMapEntry(CCoinsMap& map, CoinsCachePair& sentinel, const CoinEntry& cache_coin)
{
    CCoinsCacheEntry entry;
    SetCoinsValue(cache_coin.value, entry.coin);
    auto [iter, inserted] = map.emplace(OUTPOINT, std::move(entry));
    assert(inserted);
    if (cache_coin.IsDirty()) CCoinsCacheEntry::SetDirty(*iter, sentinel);
    if (cache_coin.IsFresh()) CCoinsCacheEntry::SetFresh(*iter, sentinel);
    return iter->second.coin.DynamicMemoryUsage();
}

static MaybeCoin GetCoinsMapEntry(const CCoinsMap& map, const COutPoint& outp = OUTPOINT)
{
    if (auto it{map.find(outp)}; it != map.end()) {
        return CoinEntry{
            it->second.coin.IsSpent() ? SPENT : it->second.coin.out.nValue,
            CoinEntry::ToState(it->second.IsDirty(), it->second.IsFresh())};
    }
    return MISSING;
}

static void WriteCoinsViewEntry(CCoinsView& view, const MaybeCoin& cache_coin)
{
    CoinsCachePair sentinel{};
    sentinel.second.SelfRef(sentinel);
    CCoinsMapMemoryResource resource;
    CCoinsMap map{0, CCoinsMap::hasher{}, CCoinsMap::key_equal{}, &resource};
    if (cache_coin) InsertCoinsMapEntry(map, sentinel, *cache_coin);
    size_t dirty_count{cache_coin && cache_coin->IsDirty()};
    auto cursor{CoinsViewCacheCursor(dirty_count, sentinel, map, /*will_erase=*/true)};
    view.BatchWrite(cursor, {});
    BOOST_CHECK_EQUAL(dirty_count, 0U);
}

class SingleEntryCacheTest
{
public:
    SingleEntryCacheTest(const CAmount base_value, const MaybeCoin& cache_coin)
    {
        auto base_cache_coin{base_value == ABSENT ? MISSING : CoinEntry{base_value, CoinEntry::State::DIRTY}};
        WriteCoinsViewEntry(base, base_cache_coin);
        if (cache_coin) {
            cache.usage() += InsertCoinsMapEntry(cache.map(), cache.sentinel(), *cache_coin);
            cache.dirty() += cache_coin->IsDirty();
        }
    }

    CCoinsView root;
    CCoinsViewCacheTest base{&root};
    CCoinsViewCacheTest cache{&base};
};

static void CheckAccessCoin(const CAmount base_value, const MaybeCoin& cache_coin, const MaybeCoin& expected)
{
    SingleEntryCacheTest test{base_value, cache_coin};
    auto& coin = test.cache.AccessCoin(OUTPOINT);
    BOOST_CHECK_EQUAL(coin.IsSpent(), !test.cache.GetCoin(OUTPOINT));
    test.cache.SelfTest(/*sanity_check=*/false);
    BOOST_CHECK_EQUAL(GetCoinsMapEntry(test.cache.map()), expected);
}

BOOST_AUTO_TEST_CASE(ccoins_access)
{
    /* Check AccessCoin behavior, requesting a coin from a cache view layered on
     * top of a base view, and checking the resulting entry in the cache after
     * the access.
     *                  Base        Cache               Expected
     */
    for (auto base_value : {ABSENT, SPENT, VALUE1}) {
        CheckAccessCoin(base_value, MISSING,            base_value == VALUE1 ? VALUE1_CLEAN : MISSING);

        CheckAccessCoin(base_value, SPENT_CLEAN,        SPENT_CLEAN       );
        CheckAccessCoin(base_value, SPENT_FRESH,        SPENT_FRESH       );
        CheckAccessCoin(base_value, SPENT_DIRTY,        SPENT_DIRTY       );
        CheckAccessCoin(base_value, SPENT_DIRTY_FRESH,  SPENT_DIRTY_FRESH );

        CheckAccessCoin(base_value, VALUE2_CLEAN,       VALUE2_CLEAN      );
        CheckAccessCoin(base_value, VALUE2_FRESH,       VALUE2_FRESH      );
        CheckAccessCoin(base_value, VALUE2_DIRTY,       VALUE2_DIRTY      );
        CheckAccessCoin(base_value, VALUE2_DIRTY_FRESH, VALUE2_DIRTY_FRESH);
    }
}

static void CheckSpendCoins(const CAmount base_value, const MaybeCoin& cache_coin, const MaybeCoin& expected)
{
    SingleEntryCacheTest test{base_value, cache_coin};
    test.cache.SpendCoin(OUTPOINT);
    test.cache.SelfTest();
    BOOST_CHECK_EQUAL(GetCoinsMapEntry(test.cache.map()), expected);
}

BOOST_AUTO_TEST_CASE(ccoins_spend)
{
    /* Check SpendCoin behavior, requesting a coin from a cache view layered on
     * top of a base view, spending, and then checking
     * the resulting entry in the cache after the modification.
     *                  Base        Cache               Expected
     */
    for (auto base_value : {ABSENT, SPENT, VALUE1}) {
        CheckSpendCoins(base_value, MISSING,            base_value == VALUE1 ? SPENT_DIRTY : MISSING);

        CheckSpendCoins(base_value, SPENT_CLEAN,        SPENT_DIRTY);
        CheckSpendCoins(base_value, SPENT_FRESH,        MISSING    );
        CheckSpendCoins(base_value, SPENT_DIRTY,        SPENT_DIRTY);
        CheckSpendCoins(base_value, SPENT_DIRTY_FRESH,  MISSING    );

        CheckSpendCoins(base_value, VALUE2_CLEAN,       SPENT_DIRTY);
        CheckSpendCoins(base_value, VALUE2_FRESH,       MISSING    );
        CheckSpendCoins(base_value, VALUE2_DIRTY,       SPENT_DIRTY);
        CheckSpendCoins(base_value, VALUE2_DIRTY_FRESH, MISSING    );
    }
}

static void CheckAddCoin(const CAmount base_value, const MaybeCoin& cache_coin, const CAmount modify_value, const CoinOrError& expected, const bool coinbase)
{
    SingleEntryCacheTest test{base_value, cache_coin};
    bool possible_overwrite{coinbase};
    auto add_coin{[&] { test.cache.AddCoin(OUTPOINT, Coin{CTxOut{modify_value, CScript{}}, 1, coinbase}, possible_overwrite); }};
    if (auto* expected_coin{std::get_if<MaybeCoin>(&expected)}) {
        add_coin();
        test.cache.SelfTest();
        BOOST_CHECK_EQUAL(GetCoinsMapEntry(test.cache.map()), *expected_coin);
    } else {
        BOOST_CHECK_EXCEPTION(add_coin(), std::logic_error, HasReason(std::get<std::string>(expected)));
    }
}

BOOST_AUTO_TEST_CASE(ccoins_add)
{
    /* Check AddCoin behavior, requesting a new coin from a cache view,
     * writing a modification to the coin, and then checking the resulting
     * entry in the cache after the modification. Verify behavior with the
     * AddCoin coinbase argument set to false, and to true.
     *               Base        Cache               Write   Expected              Coinbase
     */
    for (auto base_value : {ABSENT, SPENT, VALUE1}) {
        CheckAddCoin(base_value, MISSING,            VALUE3, VALUE3_DIRTY_FRESH,   false);
        CheckAddCoin(base_value, MISSING,            VALUE3, VALUE3_DIRTY,         true );

        CheckAddCoin(base_value, SPENT_CLEAN,        VALUE3, VALUE3_DIRTY_FRESH,   false);
        CheckAddCoin(base_value, SPENT_CLEAN,        VALUE3, VALUE3_DIRTY,         true );
        CheckAddCoin(base_value, SPENT_FRESH,        VALUE3, VALUE3_DIRTY_FRESH,   false);
        CheckAddCoin(base_value, SPENT_FRESH,        VALUE3, VALUE3_DIRTY_FRESH,   true );
        CheckAddCoin(base_value, SPENT_DIRTY,        VALUE3, VALUE3_DIRTY,         false);
        CheckAddCoin(base_value, SPENT_DIRTY,        VALUE3, VALUE3_DIRTY,         true );
        CheckAddCoin(base_value, SPENT_DIRTY_FRESH,  VALUE3, VALUE3_DIRTY_FRESH,   false);
        CheckAddCoin(base_value, SPENT_DIRTY_FRESH,  VALUE3, VALUE3_DIRTY_FRESH,   true );

        CheckAddCoin(base_value, VALUE2_CLEAN,       VALUE3, EX_OVERWRITE_UNSPENT, false);
        CheckAddCoin(base_value, VALUE2_CLEAN,       VALUE3, VALUE3_DIRTY,         true );
        CheckAddCoin(base_value, VALUE2_FRESH,       VALUE3, EX_OVERWRITE_UNSPENT, false);
        CheckAddCoin(base_value, VALUE2_FRESH,       VALUE3, VALUE3_DIRTY_FRESH,   true );
        CheckAddCoin(base_value, VALUE2_DIRTY,       VALUE3, EX_OVERWRITE_UNSPENT, false);
        CheckAddCoin(base_value, VALUE2_DIRTY,       VALUE3, VALUE3_DIRTY,         true );
        CheckAddCoin(base_value, VALUE2_DIRTY_FRESH, VALUE3, EX_OVERWRITE_UNSPENT, false);
        CheckAddCoin(base_value, VALUE2_DIRTY_FRESH, VALUE3, VALUE3_DIRTY_FRESH,   true );
    }
}

static void CheckWriteCoins(const MaybeCoin& parent, const MaybeCoin& child, const CoinOrError& expected)
{
    SingleEntryCacheTest test{ABSENT, parent};
    auto write_coins{[&] { WriteCoinsViewEntry(test.cache, child); }};
    if (auto* expected_coin{std::get_if<MaybeCoin>(&expected)}) {
        write_coins();
        test.cache.SelfTest(/*sanity_check=*/false);
        BOOST_CHECK_EQUAL(GetCoinsMapEntry(test.cache.map()), *expected_coin);
    } else {
        BOOST_CHECK_EXCEPTION(write_coins(), std::logic_error, HasReason(std::get<std::string>(expected)));
    }
}

BOOST_AUTO_TEST_CASE(ccoins_write)
{
    /* Check BatchWrite behavior, flushing one entry from a child cache to a
     * parent cache, and checking the resulting entry in the parent cache
     * after the write.
     *              Parent              Child               Expected
     */
    CheckWriteCoins(MISSING,            MISSING,            MISSING            );
    CheckWriteCoins(MISSING,            SPENT_DIRTY,        SPENT_DIRTY        );
    CheckWriteCoins(MISSING,            SPENT_DIRTY_FRESH,  MISSING            );
    CheckWriteCoins(MISSING,            VALUE2_DIRTY,       VALUE2_DIRTY       );
    CheckWriteCoins(MISSING,            VALUE2_DIRTY_FRESH, VALUE2_DIRTY_FRESH );
    CheckWriteCoins(SPENT_CLEAN,        MISSING,            SPENT_CLEAN        );
    CheckWriteCoins(SPENT_FRESH,        MISSING,            SPENT_FRESH        );
    CheckWriteCoins(SPENT_DIRTY,        MISSING,            SPENT_DIRTY        );
    CheckWriteCoins(SPENT_DIRTY_FRESH,  MISSING,            SPENT_DIRTY_FRESH  );

    CheckWriteCoins(SPENT_CLEAN,        SPENT_DIRTY,        SPENT_DIRTY        );
    CheckWriteCoins(SPENT_CLEAN,        SPENT_DIRTY_FRESH,  SPENT_DIRTY        );
    CheckWriteCoins(SPENT_FRESH,        SPENT_DIRTY,        MISSING            );
    CheckWriteCoins(SPENT_FRESH,        SPENT_DIRTY_FRESH,  MISSING            );
    CheckWriteCoins(SPENT_DIRTY,        SPENT_DIRTY,        SPENT_DIRTY        );
    CheckWriteCoins(SPENT_DIRTY,        SPENT_DIRTY_FRESH,  SPENT_DIRTY        );
    CheckWriteCoins(SPENT_DIRTY_FRESH,  SPENT_DIRTY,        MISSING            );
    CheckWriteCoins(SPENT_DIRTY_FRESH,  SPENT_DIRTY_FRESH,  MISSING            );

    CheckWriteCoins(SPENT_CLEAN,        VALUE2_DIRTY,       VALUE2_DIRTY       );
    CheckWriteCoins(SPENT_CLEAN,        VALUE2_DIRTY_FRESH, VALUE2_DIRTY       );
    CheckWriteCoins(SPENT_FRESH,        VALUE2_DIRTY,       VALUE2_DIRTY_FRESH );
    CheckWriteCoins(SPENT_FRESH,        VALUE2_DIRTY_FRESH, VALUE2_DIRTY_FRESH );
    CheckWriteCoins(SPENT_DIRTY,        VALUE2_DIRTY,       VALUE2_DIRTY       );
    CheckWriteCoins(SPENT_DIRTY,        VALUE2_DIRTY_FRESH, VALUE2_DIRTY       );
    CheckWriteCoins(SPENT_DIRTY_FRESH,  VALUE2_DIRTY,       VALUE2_DIRTY_FRESH );
    CheckWriteCoins(SPENT_DIRTY_FRESH,  VALUE2_DIRTY_FRESH, VALUE2_DIRTY_FRESH );

    CheckWriteCoins(VALUE1_CLEAN,       MISSING,            VALUE1_CLEAN       );
    CheckWriteCoins(VALUE1_FRESH,       MISSING,            VALUE1_FRESH       );
    CheckWriteCoins(VALUE1_DIRTY,       MISSING,            VALUE1_DIRTY       );
    CheckWriteCoins(VALUE1_DIRTY_FRESH, MISSING,            VALUE1_DIRTY_FRESH );
    CheckWriteCoins(VALUE1_CLEAN,       SPENT_DIRTY,        SPENT_DIRTY        );
    CheckWriteCoins(VALUE1_CLEAN,       SPENT_DIRTY_FRESH,  EX_FRESH_MISAPPLIED);
    CheckWriteCoins(VALUE1_FRESH,       SPENT_DIRTY,        MISSING            );
    CheckWriteCoins(VALUE1_FRESH,       SPENT_DIRTY_FRESH,  EX_FRESH_MISAPPLIED);
    CheckWriteCoins(VALUE1_DIRTY,       SPENT_DIRTY,        SPENT_DIRTY        );
    CheckWriteCoins(VALUE1_DIRTY,       SPENT_DIRTY_FRESH,  EX_FRESH_MISAPPLIED);
    CheckWriteCoins(VALUE1_DIRTY_FRESH, SPENT_DIRTY,        MISSING            );
    CheckWriteCoins(VALUE1_DIRTY_FRESH, SPENT_DIRTY_FRESH,  EX_FRESH_MISAPPLIED);

    CheckWriteCoins(VALUE1_CLEAN,       VALUE2_DIRTY,       VALUE2_DIRTY       );
    CheckWriteCoins(VALUE1_CLEAN,       VALUE2_DIRTY_FRESH, EX_FRESH_MISAPPLIED);
    CheckWriteCoins(VALUE1_FRESH,       VALUE2_DIRTY,       VALUE2_DIRTY_FRESH );
    CheckWriteCoins(VALUE1_FRESH,       VALUE2_DIRTY_FRESH, EX_FRESH_MISAPPLIED);
    CheckWriteCoins(VALUE1_DIRTY,       VALUE2_DIRTY,       VALUE2_DIRTY       );
    CheckWriteCoins(VALUE1_DIRTY,       VALUE2_DIRTY_FRESH, EX_FRESH_MISAPPLIED);
    CheckWriteCoins(VALUE1_DIRTY_FRESH, VALUE2_DIRTY,       VALUE2_DIRTY_FRESH );
    CheckWriteCoins(VALUE1_DIRTY_FRESH, VALUE2_DIRTY_FRESH, EX_FRESH_MISAPPLIED);

    // The checks above omit cases where the child state is not DIRTY, since
    // they would be too repetitive (the parent cache is never updated in these
    // cases). The loop below covers these cases and makes sure the parent cache
    // is always left unchanged.
    for (const MaybeCoin& parent : {MISSING,
                                    SPENT_CLEAN, SPENT_DIRTY, SPENT_FRESH, SPENT_DIRTY_FRESH,
                                    VALUE1_CLEAN, VALUE1_DIRTY, VALUE1_FRESH, VALUE1_DIRTY_FRESH}) {
        for (const MaybeCoin& child : {MISSING,
                                       SPENT_CLEAN, SPENT_FRESH,
                                       VALUE2_CLEAN, VALUE2_FRESH}) {
            auto expected{CoinOrError{parent}}; // TODO test failure cases as well
            CheckWriteCoins(parent, child, expected);
        }
    }
}

struct FlushTest : BasicTestingSetup {
Coin MakeCoin()
{
    Coin coin;
    coin.out.nValue = m_rng.rand32();
    coin.nHeight = m_rng.randrange(4096);
    coin.fCoinBase = 0;
    return coin;
}


//! For CCoinsViewCache instances backed by either another cache instance or
//! leveldb, test cache behavior and flag state (DIRTY/FRESH) by
//!
//! 1. Adding a random coin to the child-most cache,
//! 2. Flushing all caches (without erasing),
//! 3. Ensure the entry still exists in the cache and has been written to parent,
//! 4. (if `do_erasing_flush`) Flushing the caches again (with erasing),
//! 5. (if `do_erasing_flush`) Ensure the entry has been written to the parent and is no longer in the cache,
//! 6. Spend the coin, ensure it no longer exists in the parent.
//!
void TestFlushBehavior(
    CCoinsViewCacheTest* view,
    CCoinsViewDB& base,
    std::vector<std::unique_ptr<CCoinsViewCacheTest>>& all_caches,
    bool do_erasing_flush)
{
    size_t cache_usage;
    size_t cache_size;

    auto flush_all = [this, &all_caches](bool erase) {
        // Flush in reverse order to ensure that flushes happen from children up.
        for (auto i = all_caches.rbegin(); i != all_caches.rend(); ++i) {
            auto& cache = *i;
            cache->SanityCheck();
            // hashBlock must be filled before flushing to disk; value is
            // unimportant here. This is normally done during connect/disconnect block.
            cache->SetBestBlock(m_rng.rand256());
            erase ? cache->Flush() : cache->Sync();
        }
    };

    Txid txid = Txid::FromUint256(m_rng.rand256());
    COutPoint outp = COutPoint(txid, 0);
    Coin coin = MakeCoin();
    // Ensure the coins views haven't seen this coin before.
    BOOST_CHECK(!base.HaveCoin(outp));
    BOOST_CHECK(!view->HaveCoin(outp));

    // --- 1. Adding a random coin to the child cache
    //
    view->AddCoin(outp, Coin(coin), false);

    cache_usage = view->DynamicMemoryUsage();
    cache_size = view->map().size();

    // `base` shouldn't have coin (no flush yet) but `view` should have cached it.
    BOOST_CHECK(!base.HaveCoin(outp));
    BOOST_CHECK(view->HaveCoin(outp));

    BOOST_CHECK_EQUAL(GetCoinsMapEntry(view->map(), outp), CoinEntry(coin.out.nValue, CoinEntry::State::DIRTY_FRESH));

    // --- 2. Flushing all caches (without erasing)
    //
    flush_all(/*erase=*/ false);

    // CoinsMap usage should be unchanged since we didn't erase anything.
    BOOST_CHECK_EQUAL(cache_usage, view->DynamicMemoryUsage());
    BOOST_CHECK_EQUAL(cache_size, view->map().size());

    // --- 3. Ensuring the entry still exists in the cache and has been written to parent
    //
    BOOST_CHECK_EQUAL(GetCoinsMapEntry(view->map(), outp), CoinEntry(coin.out.nValue, CoinEntry::State::CLEAN)); // State should have been wiped.

    // Both views should now have the coin.
    BOOST_CHECK(base.HaveCoin(outp));
    BOOST_CHECK(view->HaveCoin(outp));

    if (do_erasing_flush) {
        // --- 4. Flushing the caches again (with erasing)
        //
        flush_all(/*erase=*/ true);

        // Memory does not necessarily go down due to the map using a memory pool
        BOOST_TEST(view->DynamicMemoryUsage() <= cache_usage);
        // Size of the cache must go down though
        BOOST_TEST(view->map().size() < cache_size);

        // --- 5. Ensuring the entry is no longer in the cache
        //
        BOOST_CHECK(!GetCoinsMapEntry(view->map(), outp));
        view->AccessCoin(outp);
        BOOST_CHECK_EQUAL(GetCoinsMapEntry(view->map(), outp), CoinEntry(coin.out.nValue, CoinEntry::State::CLEAN));
    }

    // Can't overwrite an entry without specifying that an overwrite is
    // expected.
    BOOST_CHECK_THROW(
        view->AddCoin(outp, Coin(coin), /*possible_overwrite=*/ false),
        std::logic_error);

    // --- 6. Spend the coin.
    //
    BOOST_CHECK(view->SpendCoin(outp));

    // The coin should be in the cache, but spent and marked dirty.
    BOOST_CHECK_EQUAL(GetCoinsMapEntry(view->map(), outp), SPENT_DIRTY);
    BOOST_CHECK(!view->HaveCoin(outp)); // Coin should be considered spent in `view`.
    BOOST_CHECK(base.HaveCoin(outp));  // But coin should still be unspent in `base`.

    flush_all(/*erase=*/ false);

    // Coin should be considered spent in both views.
    BOOST_CHECK(!view->HaveCoin(outp));
    BOOST_CHECK(!base.HaveCoin(outp));

    // Spent coin should not be spendable.
    BOOST_CHECK(!view->SpendCoin(outp));

    // --- Bonus check: ensure that a coin added to the base view via one cache
    //     can be spent by another cache which has never seen it.
    //
    txid = Txid::FromUint256(m_rng.rand256());
    outp = COutPoint(txid, 0);
    coin = MakeCoin();
    BOOST_CHECK(!base.HaveCoin(outp));
    BOOST_CHECK(!all_caches[0]->HaveCoin(outp));
    BOOST_CHECK(!all_caches[1]->HaveCoin(outp));

    all_caches[0]->AddCoin(outp, std::move(coin), false);
    all_caches[0]->Sync();
    BOOST_CHECK(base.HaveCoin(outp));
    BOOST_CHECK(all_caches[0]->HaveCoin(outp));
    BOOST_CHECK(!all_caches[1]->HaveCoinInCache(outp));

    BOOST_CHECK(all_caches[1]->SpendCoin(outp));
    flush_all(/*erase=*/ false);
    BOOST_CHECK(!base.HaveCoin(outp));
    BOOST_CHECK(!all_caches[0]->HaveCoin(outp));
    BOOST_CHECK(!all_caches[1]->HaveCoin(outp));

    flush_all(/*erase=*/ true); // Erase all cache content.

    // --- Bonus check 2: ensure that a FRESH, spent coin is deleted by Sync()
    //
    txid = Txid::FromUint256(m_rng.rand256());
    outp = COutPoint(txid, 0);
    coin = MakeCoin();
    CAmount coin_val = coin.out.nValue;
    BOOST_CHECK(!base.HaveCoin(outp));
    BOOST_CHECK(!all_caches[0]->HaveCoin(outp));
    BOOST_CHECK(!all_caches[1]->HaveCoin(outp));

    // Add and spend from same cache without flushing.
    all_caches[0]->AddCoin(outp, std::move(coin), false);

    // Coin should be FRESH in the cache.
    BOOST_CHECK_EQUAL(GetCoinsMapEntry(all_caches[0]->map(), outp), CoinEntry(coin_val, CoinEntry::State::DIRTY_FRESH));
    // Base shouldn't have seen coin.
    BOOST_CHECK(!base.HaveCoin(outp));

    BOOST_CHECK(all_caches[0]->SpendCoin(outp));
    all_caches[0]->Sync();

    // Ensure there is no sign of the coin after spend/flush.
    BOOST_CHECK(!GetCoinsMapEntry(all_caches[0]->map(), outp));
    BOOST_CHECK(!all_caches[0]->HaveCoinInCache(outp));
    BOOST_CHECK(!base.HaveCoin(outp));
}
}; // struct FlushTest

BOOST_FIXTURE_TEST_CASE(ccoins_flush_behavior, FlushTest)
{
    // Create two in-memory caches atop a leveldb view.
    CCoinsViewDB base{{.path = "test", .cache_bytes = 1 << 23, .memory_only = true}, {}};
    std::vector<std::unique_ptr<CCoinsViewCacheTest>> caches;
    caches.push_back(std::make_unique<CCoinsViewCacheTest>(&base));
    caches.push_back(std::make_unique<CCoinsViewCacheTest>(caches.back().get()));

    for (const auto& view : caches) {
        TestFlushBehavior(view.get(), base, caches, /*do_erasing_flush=*/false);
        TestFlushBehavior(view.get(), base, caches, /*do_erasing_flush=*/true);
    }
}

BOOST_FIXTURE_TEST_CASE(coins_db_leveldb_layout, FlushTest)
{
    auto level2_files{[](CCoinsViewDB& base) {
        return *Assert(ToIntegral<int>(*Assert(base.GetDBProperty("leveldb.num-files-at-level2"))));
    }};
    const COutPoint outpoint{Txid::FromUint256(m_rng.rand256()), 0};
    const Coin coin{MakeCoin()};
    const uint256 block_hash{m_rng.rand256()};

    CCoinsViewDB base{{.path = m_args.GetDataDirBase() / "coins_db_leveldb_layout", .cache_bytes = 1_MiB, .wipe_data = true}, {}};
    CCoinsViewCache cache{&base};

    cache.EmplaceCoinInternalDANGER(COutPoint{outpoint}, Coin{coin});
    cache.SetBestBlock(block_hash);
    cache.Sync();

    BOOST_CHECK_EQUAL(level2_files(base), 0);
    WITH_LOCK(::cs_main, return base.CompactFull()).wait();
    BOOST_CHECK_EQUAL(level2_files(base), 1);

    BOOST_CHECK(*Assert(base.GetCoin(outpoint)) == coin);
    BOOST_CHECK_EQUAL(base.GetBestBlock(), block_hash);
}

BOOST_AUTO_TEST_CASE(coins_resource_is_used)
{
    CCoinsMapMemoryResource resource;
    PoolResourceTester::CheckAllDataAccountedFor(resource);

    {
        CCoinsMap map{0, CCoinsMap::hasher{}, CCoinsMap::key_equal{}, &resource};
        BOOST_TEST(memusage::DynamicUsage(map) >= resource.ChunkSizeBytes());

        map.reserve(1000);

        // The resource has preallocated a chunk, so we should have space for at several nodes without the need to allocate anything else.
        const auto usage_before = memusage::DynamicUsage(map);

        COutPoint out_point{};
        for (size_t i = 0; i < 1000; ++i) {
            out_point.n = i;
            map[out_point];
        }
        BOOST_TEST(usage_before == memusage::DynamicUsage(map));
    }

    PoolResourceTester::CheckAllDataAccountedFor(resource);
}

BOOST_AUTO_TEST_CASE(ccoins_addcoin_exception_keeps_usage_balanced)
{
    CCoinsView root;
    CCoinsViewCacheTest cache{&root};

    const COutPoint outpoint{Txid::FromUint256(m_rng.rand256()), m_rng.rand32()};

    const Coin coin1{CTxOut{m_rng.randrange(10), CScript{} << m_rng.randbytes(CScriptBase::STATIC_SIZE + 1)}, 1, false};
    cache.AddCoin(outpoint, Coin{coin1}, /*possible_overwrite=*/false);
    cache.SelfTest();

    const Coin coin2{CTxOut{m_rng.randrange(20), CScript{} << m_rng.randbytes(CScriptBase::STATIC_SIZE + 2)}, 2, false};
    BOOST_CHECK_THROW(cache.AddCoin(outpoint, Coin{coin2}, /*possible_overwrite=*/false), std::logic_error);
    cache.SelfTest();

    BOOST_CHECK(cache.AccessCoin(outpoint) == coin1);
}

BOOST_AUTO_TEST_CASE(ccoins_emplace_duplicate_keeps_usage_balanced)
{
    CCoinsView root;
    CCoinsViewCacheTest cache{&root};

    const COutPoint outpoint{Txid::FromUint256(m_rng.rand256()), m_rng.rand32()};

    const Coin coin1{CTxOut{m_rng.randrange(10), CScript{} << m_rng.randbytes(CScriptBase::STATIC_SIZE + 1)}, 1, false};
    cache.EmplaceCoinInternalDANGER(COutPoint{outpoint}, Coin{coin1});
    cache.SelfTest();

    const Coin coin2{CTxOut{m_rng.randrange(20), CScript{} << m_rng.randbytes(CScriptBase::STATIC_SIZE + 2)}, 2, false};
    cache.EmplaceCoinInternalDANGER(COutPoint{outpoint}, Coin{coin2});
    cache.SelfTest();

    BOOST_CHECK(cache.AccessCoin(outpoint) == coin1);
}

BOOST_AUTO_TEST_CASE(ccoins_reset_guard)
{
    CCoinsViewTest root{m_rng};
    CCoinsViewCache root_cache{&root};
    uint256 base_best_block{m_rng.rand256()};
    root_cache.SetBestBlock(base_best_block);
    root_cache.Flush();

    CCoinsViewCache cache{&root};

    const COutPoint outpoint{Txid::FromUint256(m_rng.rand256()), m_rng.rand32()};

    const Coin coin{CTxOut{m_rng.randrange(10), CScript{} << m_rng.randbytes(CScriptBase::STATIC_SIZE + 1)}, 1, false};
    cache.EmplaceCoinInternalDANGER(COutPoint{outpoint}, Coin{coin});
    BOOST_CHECK_EQUAL(cache.GetDirtyCount(), 1U);

    uint256 cache_best_block{m_rng.rand256()};
    cache.SetBestBlock(cache_best_block);

    {
        const auto reset_guard{cache.CreateResetGuard()};
        BOOST_CHECK(cache.AccessCoin(outpoint) == coin);
        BOOST_CHECK(!cache.AccessCoin(outpoint).IsSpent());
        BOOST_CHECK_EQUAL(cache.GetCacheSize(), 1);
        BOOST_CHECK_EQUAL(cache.GetDirtyCount(), 1);
        BOOST_CHECK_EQUAL(cache.GetBestBlock(), cache_best_block);
        BOOST_CHECK(!root_cache.HaveCoinInCache(outpoint));
    }

    BOOST_CHECK(cache.AccessCoin(outpoint).IsSpent());
    BOOST_CHECK_EQUAL(cache.GetCacheSize(), 0);
    BOOST_CHECK_EQUAL(cache.GetDirtyCount(), 0);
    BOOST_CHECK_EQUAL(cache.GetBestBlock(), base_best_block);
    BOOST_CHECK(!root_cache.HaveCoinInCache(outpoint));

    // Using a reset guard again is idempotent
    {
        const auto reset_guard{cache.CreateResetGuard()};
    }

    BOOST_CHECK(cache.AccessCoin(outpoint).IsSpent());
    BOOST_CHECK_EQUAL(cache.GetCacheSize(), 0);
    BOOST_CHECK_EQUAL(cache.GetDirtyCount(), 0U);
    BOOST_CHECK_EQUAL(cache.GetBestBlock(), base_best_block);
    BOOST_CHECK(!root_cache.HaveCoinInCache(outpoint));

    // Flush should be a no-op after reset.
    cache.Flush();
    BOOST_CHECK_EQUAL(cache.GetDirtyCount(), 0U);
}

BOOST_AUTO_TEST_CASE(ccoins_peekcoin)
{
    CCoinsViewTest base{m_rng};

    // Populate the base view with a coin.
    const COutPoint outpoint{Txid::FromUint256(m_rng.rand256()), m_rng.rand32()};
    const Coin coin{CTxOut{m_rng.randrange(10), CScript{}}, 1, false};
    {
        CCoinsViewCache cache{&base};
        cache.AddCoin(outpoint, Coin{coin}, /*possible_overwrite=*/false);
        cache.Flush();
    }

    // Verify PeekCoin can read through the cache stack without mutating the intermediate cache.
    CCoinsViewCacheTest main_cache{&base};
    const auto fetched{main_cache.PeekCoin(outpoint)};
    BOOST_CHECK(fetched.has_value());
    BOOST_CHECK(*fetched == coin);
    BOOST_CHECK(!main_cache.HaveCoinInCache(outpoint));
}

BOOST_AUTO_TEST_SUITE_END()
