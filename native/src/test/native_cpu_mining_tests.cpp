// SPDX-License-Identifier: MIT
#include <node/cpu_mining.h>
#include <chain.h>
#include <common/args.h>
#include <script/script.h>
#include <pow.h>
#include <primitives/block.h>
#include <test/util/setup_common.h>
#include <validation.h>
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <thread>
using namespace std::chrono_literals;

BOOST_FIXTURE_TEST_SUITE(native_cpu_mining_tests, RegTestingSetup)

BOOST_AUTO_TEST_CASE(opt_in_and_continuous_randomx)
{
    const CScript script=CScript()<<OP_TRUE;
    BOOST_CHECK_THROW(node::CpuMiningSession(m_node,CScript{},1),std::runtime_error);
    BOOST_CHECK_THROW(node::CpuMiningSession(m_node,script,0),std::runtime_error);
    {
        LOCK(cs_main);
        BOOST_REQUIRE_EQUAL(m_node.chainman->ActiveChain().Height(),0);
    }
    BOOST_REQUIRE(node::CpuMiningReady(m_node));
    node::CpuMiningSession miner(m_node,script,2);
    const auto deadline=std::chrono::steady_clock::now()+300s;
    while(miner.status().accepted<3 && std::chrono::steady_clock::now()<deadline) {
        BOOST_REQUIRE(miner.status().state!="Mining error");
        std::this_thread::sleep_for(100ms);
    }
    BOOST_REQUIRE_GE(miner.status().accepted,3U);
    miner.requestStop();
    const auto stop_deadline=std::chrono::steady_clock::now()+180s;
    while(!miner.status().finished && std::chrono::steady_clock::now()<stop_deadline)
        std::this_thread::sleep_for(100ms);
    BOOST_REQUIRE(miner.status().finished);
    BOOST_CHECK(miner.status().state=="Stopped");
    int height;
    {
        LOCK(cs_main);
        height=m_node.chainman->ActiveChain().Height();
        BOOST_CHECK_GE(height,3);
    }
    std::this_thread::sleep_for(500ms);
    {
        LOCK(cs_main);
        BOOST_CHECK_EQUAL(m_node.chainman->ActiveChain().Height(),height);
    }
    BOOST_CHECK_EQUAL(miner.status().accepted,static_cast<std::uint64_t>(height));
    // Empty mempool fixture: each accepted coinbase must equal the native
    // subsidy at its actual height. This is not wallet-credit evidence.
    CAmount expected{0};
    for (int h=1;h<=height;++h)
        expected+=GetBlockSubsidy(h,m_node.chainman->GetConsensus());
    BOOST_CHECK_EQUAL(miner.status().accepted_coinbase_value,expected);
}

BOOST_AUTO_TEST_CASE(connected_genesis_gate)
{
    BOOST_REQUIRE(node::CpuMiningReady(m_node));
    auto& manager=*m_node.chainman;
    // Simulate the block-file index loading gate only in this disposable
    // fixture; do not change consensus validity or chain parameters.
    const bool indexed=manager.m_blockman.m_blockfiles_indexed.exchange(false);
    const bool during_loading=node::CpuMiningReady(m_node);
    manager.m_blockman.m_blockfiles_indexed.store(indexed);
    BOOST_CHECK(!during_loading);
    BOOST_CHECK(node::CpuMiningReady(m_node));
}

BOOST_AUTO_TEST_CASE(immediate_stop_and_restart)
{
    const CScript script=CScript()<<OP_TRUE;
    for (unsigned i=0;i<3;++i) {
        node::CpuMiningSession miner(m_node,script,2);
        miner.requestStop();
        const auto deadline=std::chrono::steady_clock::now()+30s;
        while(!miner.status().finished && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(20ms);
        BOOST_REQUIRE(miner.status().finished);
        BOOST_CHECK_EQUAL(miner.status().state,"Stopped");
        BOOST_CHECK_EQUAL(miner.status().hashes_per_second,0);
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_FIXTURE_TEST_SUITE(native_mainnet_mining_gate_tests, TestingSetup)
BOOST_AUTO_TEST_CASE(mainnet_always_rejected)
{
    const CScript script=CScript()<<OP_TRUE;
    BOOST_CHECK(!node::CpuMiningReady(m_node));
    BOOST_CHECK_THROW(node::CpuMiningSession(m_node,script,2),std::runtime_error);
}
BOOST_AUTO_TEST_SUITE_END()
