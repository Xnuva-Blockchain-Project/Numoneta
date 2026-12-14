// Copyright (c) 2026 Xnuva Blockchain Project
#include <boost/test/unit_test.hpp>
#include <xnuva/randomx.h>
#include <xnuva/shared_randomx_adapter.h>

BOOST_AUTO_TEST_SUITE(xnuva_shared_randomx_tests)

BOOST_AUTO_TEST_CASE(frozen_reference_and_modified_header)
{
    CBlockHeader header{};
    header.nVersion = 1;
    header.hashMerkleRoot = uint256{"fb923316be9e4f5db3467d8c2d159bb3a27fa9ba2c71703c078a0ea7ccb676e8"};
    header.nTime = 1788642000;
    header.nBits = 0x207fffff;
    header.nNonce = 0;
    // Historical synthetic vector, not the production genesis.
    const xnuva::RandomXSeed seed{0, uint256{"2d95b3b13732ae491122eaacd12098b297ddbb0180f0f6bdfaeee555be491aae"}};
    const auto reference = xnuva::RandomXHeaderHashV2(header, seed.block_id);
    BOOST_REQUIRE_EQUAL(reference.GetHex(),
        "80b59afe417178f46435a111204c14604d13971b812588e612597a50f9717085");
    xnuva::RandomXLightCache inherited{seed};
    BOOST_REQUIRE(inherited.HashHeader(header) == reference);
    using xnuva::randomx_foundation::LightMode;
    for (auto mode : {LightMode::Portable, LightMode::Recommended}) {
        xnuva::shared_adapter::LightContext shared{seed, mode, 2};
        BOOST_CHECK(shared.HashHeader(header, 0) == reference);
        BOOST_CHECK(shared.HashHeader(header, 1) == reference);
        auto changed = header;
        ++changed.nNonce;
        const auto expected = inherited.HashHeader(changed);
        BOOST_CHECK(expected != reference);
        BOOST_CHECK(shared.HashHeader(changed, 1) == expected);
        BOOST_CHECK(shared.HashHeader(header, 0) == reference);
        BOOST_CHECK_THROW(shared.HashHeader(header, 2), std::out_of_range);
        BOOST_TEST_MESSAGE("Requested mode: " << static_cast<int>(mode)
            << "; actual mode: " << static_cast<int>(shared.ActiveMode()));
    }
}

BOOST_AUTO_TEST_CASE(seed_epoch_and_competing_seed_bytes)
{
    BOOST_CHECK_EQUAL(xnuva::RandomXSeedHeight(2112), 0U);
    BOOST_CHECK_EQUAL(xnuva::RandomXSeedHeight(2113), 2048U);
    BOOST_CHECK_EQUAL(xnuva::RandomXSeedHeight(4160), 2048U);
    BOOST_CHECK_EQUAL(xnuva::RandomXSeedHeight(4161), 4096U);
    CBlockHeader header{};
    header.nVersion = 1;
    header.nBits = 0x207fffff;
    using xnuva::randomx_foundation::LightMode;
    uint256 previous;
    bool first = true;
    for (const auto& id : {uint256{1}, uint256{2}}) {
        const xnuva::RandomXSeed seed{2048, id};
        const auto expected = xnuva::RandomXHeaderHashV2(header, id);
        xnuva::shared_adapter::LightContext shared{seed, LightMode::Portable};
        BOOST_CHECK(shared.HashHeader(header) == expected);
        if (!first) BOOST_CHECK(expected != previous);
        previous = expected;
        first = false;
    }
}

BOOST_AUTO_TEST_SUITE_END()
