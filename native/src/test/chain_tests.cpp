// Copyright (c) The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <boost/test/unit_test.hpp>

#include <chain.h>
#include <chainparams.h>
#include <validation.h>
#include <numoneta/proof_type.h>
#include <limits>
#include <test/util/setup_common.h>

#include <memory>

BOOST_FIXTURE_TEST_SUITE(chain_tests, BasicTestingSetup)

namespace {

const CBlockIndex* NaiveGetAncestor(const CBlockIndex* a, int height)
{
    while (a->nHeight > height) {
        a = a->pprev;
    }
    BOOST_REQUIRE_EQUAL(a->nHeight, height);
    return a;
}

const CBlockIndex* NaiveLastCommonAncestor(const CBlockIndex* a, const CBlockIndex* b)
{
    while (a->nHeight > b->nHeight) {
        a = a->pprev;
    }
    while (b->nHeight > a->nHeight) {
        b = b->pprev;
    }
    while (a != b) {
        BOOST_REQUIRE_EQUAL(a->nHeight, b->nHeight);
        a = a->pprev;
        b = b->pprev;
    }
    BOOST_REQUIRE_EQUAL(a, b);
    return a;
}

} // namespace

BOOST_AUTO_TEST_CASE(chain_test)
{
    FastRandomContext ctx;
    std::vector<std::unique_ptr<CBlockIndex>> block_index;
    // Run 10 iterations of the whole test.
    for (int i = 0; i < 10; ++i) {
        block_index.clear();
        // Create genesis block.
        auto genesis = std::make_unique<CBlockIndex>();
        genesis->nHeight = 0;
        block_index.push_back(std::move(genesis));
        // Create 10000 more blocks.
        for (int b = 0; b < 10000; ++b) {
            auto new_index = std::make_unique<CBlockIndex>();
            // 95% of blocks build on top of the last block; the others fork off randomly.
            if (ctx.randrange(20) != 0) {
                new_index->pprev = block_index.back().get();
            } else {
                new_index->pprev = block_index[ctx.randrange(block_index.size())].get();
            }
            new_index->nHeight = new_index->pprev->nHeight + 1;
            new_index->BuildSkip();
            block_index.push_back(std::move(new_index));
        }
        // Run 10000 random GetAncestor queries.
        for (int q = 0; q < 10000; ++q) {
            const CBlockIndex* block = block_index[ctx.randrange(block_index.size())].get();
            unsigned height = ctx.randrange<unsigned>(block->nHeight + 1);
            const CBlockIndex* result = block->GetAncestor(height);
            BOOST_CHECK(result == NaiveGetAncestor(block, height));
        }
        // Run 10000 random LastCommonAncestor queries.
        for (int q = 0; q < 10000; ++q) {
            const CBlockIndex* block1 = block_index[ctx.randrange(block_index.size())].get();
            const CBlockIndex* block2 = block_index[ctx.randrange(block_index.size())].get();
            const CBlockIndex* result = LastCommonAncestor(block1, block2);
            BOOST_CHECK(result == NaiveLastCommonAncestor(block1, block2));
        }
    }
}

// The historical boundary must retain its original work denominator.
// Forward stake tips must use the preceding actual work target instead.
BOOST_AUTO_TEST_CASE(numoneta_equivalent_work_time)
{
    const auto configured = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    BOOST_REQUIRE(configured.numoneta_historical);
#ifdef NUMONETA_MAINNET_REVIVAL
    BOOST_REQUIRE(configured.numoneta_forward);
    BOOST_CHECK(!configured.NumonetaShieldActive(175168));
    BOOST_CHECK(configured.NumonetaShieldActive(175169));
    BOOST_CHECK_EQUAL(configured.numoneta_shield.protected_cost,1U);
    BOOST_CHECK_EQUAL(configured.numoneta_shield.block_limit,16U);
#else
    BOOST_REQUIRE(!configured.numoneta_forward);
#endif
    auto inactive=configured;
    inactive.numoneta_forward=false;
    BOOST_CHECK_EQUAL(inactive.nPowTargetSpacing, 60);
    BOOST_CHECK_EQUAL(inactive.numoneta_forward_spacing, 120);
    auto params = inactive;
    params.numoneta_forward = true; // isolated profile fixture, not network activation
    const auto other = CreateChainParams(*m_node.args, ChainType::REGTEST)->GetConsensus();
    CBlockIndex historical, work, stake;
    historical.nHeight = 175168;
    historical.nVersion = 1;
    historical.nBits = 0x1f07ffff;
    historical.nChainWork = GetBitsProof(historical.nBits);
    work.nHeight = 175169;
    work.nVersion = 1;
    work.nBits = 0x1f07ffff;
    work.pprev = &historical;
    work.nChainWork = historical.nChainWork + GetBitsProof(work.nBits);
    stake.nHeight = 175170;
    stake.nVersion = static_cast<int32_t>(numoneta::candidate::STAKE_VERSION_BIT);
    stake.nBits = 0x1f07ffff;
    stake.pprev = &work;
    stake.nChainWork = work.nChainWork;

    CBlockHeader stake_header;
    stake_header.nVersion = stake.nVersion;
    stake_header.nBits = stake.nBits;
    const auto raw = GetBitsProof(stake.nBits);
    BOOST_CHECK(GetBlockProof(stake, params) == arith_uint256{});
    BOOST_CHECK(GetBlockProof(stake_header, stake.nHeight, params) == arith_uint256{});
    BOOST_CHECK(GetBlockProof(stake_header, historical.nHeight, params) == raw);
    BOOST_CHECK(GetBlockProof(stake, inactive) == raw);
    BOOST_CHECK(GetBlockProof(stake, other) == raw);
    BOOST_CHECK(GetBlockProof(stake_header, stake.nHeight, inactive) == raw);
    BOOST_CHECK(GetBlockProof(stake_header, stake.nHeight, other) == raw);
    auto wrong_genesis = params;
    wrong_genesis.hashGenesisBlock = other.hashGenesisBlock;
    BOOST_CHECK(GetBlockProof(stake, wrong_genesis) == raw);
    BOOST_CHECK(LastWorkIndex(&stake, params) == &work);
    BOOST_CHECK(LastWorkIndex(&stake, inactive) == &stake);
    BuildNumonetaWorkHistory(work,params);
    BuildNumonetaWorkHistory(stake,params);
    BOOST_CHECK_EQUAL(work.numoneta_work_count,1);
    BOOST_CHECK_EQUAL(stake.numoneta_work_count,1);
    BOOST_CHECK(stake.numoneta_last_work==&work);
    BOOST_CHECK(stake.numoneta_asert_anchor==&work);
    BOOST_CHECK(stake.numoneta_has_stake);
    const std::vector<CBlockHeader> headers{stake_header, stake_header};
    BOOST_CHECK(CalculateClaimedHeadersWork(headers, historical.nHeight - 1, params) == raw);
    BOOST_CHECK(CalculateClaimedHeadersWork(headers, historical.nHeight - 1, inactive) == raw + raw);
    BOOST_CHECK(CalculateClaimedHeadersWork(headers, historical.nHeight - 1, other) == raw + raw);
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(work, historical, historical, params), 60);
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(work, historical, work, inactive), 60);
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(work, historical, work, params), 120);
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(stake, historical, stake, params), params.numoneta_work_lane_spacing);
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(historical, stake, stake, params), -int64_t{params.numoneta_work_lane_spacing});
    stake.pprev = nullptr;
    BOOST_CHECK_EQUAL(GetBlockProofEquivalentTime(stake, historical, stake, params),
                      std::numeric_limits<int64_t>::max());
}

BOOST_AUTO_TEST_SUITE_END()
