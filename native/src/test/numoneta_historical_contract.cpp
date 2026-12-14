// SPDX-License-Identifier: MIT
// Pure in-memory native historical contracts. No node, wallet, disk or network.
#include <chain.h>
#include <chainparamsbase.h>
#include <common/args.h>
#include <clientversion.h>
#include <consensus/amount.h>
#include <consensus/consensus.h>
#include <deploymentstatus.h>
#include <kernel/chainparams.h>
#include <pow.h>
#include <numoneta/pow_policy.h>
#include <numoneta/forward_policy.h>
#include <xnuva/pow_validation.h>
#include <xnuva/randomx.h>
#include <xnuva/randomx_seed_tracker.h>
#include <numoneta/eligibility_policy.h>
#include <xnuva/randomx_context.h>
#include <primitives/block.h>
#include <versionbits.h>
#include <util/translation.h>

#include <deque>
#include <iostream>
#include <stdexcept>
#include <vector>

// Same untranslated callback used by the upstream CLI and test harness.
const TranslateFn G_TRANSLATION_FUN{nullptr};

namespace {
void Require(bool result, const char* message)
{
    if (!result) throw std::runtime_error(message);
}

void Append(std::deque<CBlockIndex>& blocks, uint32_t time, int32_t version, uint32_t bits)
{
    CBlockIndex* previous = blocks.empty() ? nullptr : &blocks.back();
    const int height = static_cast<int>(blocks.size());
    auto& index = blocks.emplace_back();
    index.pprev = previous;
    index.nHeight = height;
    index.nTime = time;
    index.nVersion = version;
    index.nBits = bits;
    index.BuildSkip();
}

void TestLegacyActivation(const Consensus::Params& params)
{
    constexpr uint32_t PERIOD = 2016;
    constexpr uint32_t START = 1505736000;
    constexpr uint32_t TIMEOUT = 1510704000;
    constexpr int32_t SIGNAL = 0x20000002;
    constexpr int32_t NO_SIGNAL = 0x20000000;

    // Original CSV window already expired when the first period ends.
    std::deque<CBlockIndex> good;
    VersionBitsCache good_cache;
    for (uint32_t i = 0; i < PERIOD; ++i) Append(good, START, NO_SIGNAL, 0x1d00ffff);
    Require(!DeploymentActiveAfter(&good.back(), params, Consensus::DEPLOYMENT_CSV, good_cache), "CSV incorrectly active");
    Require(!DeploymentActiveAfter(&good.back(), params, Consensus::DEPLOYMENT_SEGWIT, good_cache), "SegWit activated too early");
    // Exactly 1916 signals before timeout; lock-in, then one full period.
    for (uint32_t i = 0; i < PERIOD; ++i) Append(good, START + 60, i < 1916 ? SIGNAL : NO_SIGNAL, 0x1d00ffff);
    Require(!DeploymentActiveAfter(&good.back(), params, Consensus::DEPLOYMENT_SEGWIT, good_cache), "SegWit skipped lock-in");
    for (uint32_t i = 0; i < PERIOD; ++i) Append(good, TIMEOUT + 1, NO_SIGNAL, 0x1d00ffff);
    Require(DeploymentActiveAfter(&good.back(), params, Consensus::DEPLOYMENT_SEGWIT, good_cache), "SegWit failed to activate after lock-in");
    Require(!DeploymentActiveAfter(&good.back(), params, Consensus::DEPLOYMENT_CSV, good_cache), "expired CSV became active");

    // Same threshold at timeout must fail under historical BIP9.
    std::deque<CBlockIndex> late;
    VersionBitsCache late_cache;
    for (uint32_t i = 0; i < PERIOD; ++i) Append(late, START, NO_SIGNAL, 0x1d00ffff);
    for (uint32_t i = 0; i < PERIOD; ++i) Append(late, TIMEOUT, SIGNAL, 0x1d00ffff);
    for (uint32_t i = 0; i < PERIOD; ++i) Append(late, TIMEOUT + 1, SIGNAL, 0x1d00ffff);
    Require(!DeploymentActiveAfter(&late.back(), params, Consensus::DEPLOYMENT_SEGWIT, late_cache), "late signalling overrode historical timeout");
    auto modern = params;
    modern.vDeployments[Consensus::DEPLOYMENT_NUMT_LEGACY_SEGWIT].legacy_timeout_first = false;
    VersionBitsCache modern_cache;
    Require(modern_cache.IsActiveAfter(&late.back(), modern, Consensus::DEPLOYMENT_NUMT_LEGACY_SEGWIT), "modern control did not distinguish timeout ordering");
}

void TestDifficulty(const Consensus::Params& params)
{
    std::deque<CBlockIndex> chain;
    constexpr uint32_t BITS = 0x1c0ffff0;
    CBlockHeader candidate{};
    for (uint32_t i = 0; i < 10; ++i) Append(chain, 1000 + (600*i)/9, 1, BITS);
    Require(GetNextWorkRequired(&chain[8], &candidate, params) == BITS, "non-boundary retarget");
    Require(GetNextWorkRequired(&chain.back(), &candidate, params) == BITS, "600 second retarget");
    chain.back().nTime = 1150;
    Require(GetNextWorkRequired(&chain.back(), &candidate, params) == 0x1c03fffc, "quarter target");
    chain.back().nTime = 3400;
    Require(GetNextWorkRequired(&chain.back(), &candidate, params) == 0x1c3fffc0, "fourfold target");
    Require(!PermittedDifficultyTransition(params, 9, BITS, 0x1c03fffc), "non-boundary transition allowed");
    Require(PermittedDifficultyTransition(params, 10, BITS, 0x1c03fffc), "valid quarter target rejected");
    Require(!PermittedDifficultyTransition(params, 10, BITS, 0x1c03fffb), "excessive difficulty allowed");
    Require(!PermittedDifficultyTransition(params, 175169, BITS, BITS), "revival header permitted");
}
}

int main()
{
    try {
        const auto chain = CChainParams::Main();
        const auto& params = chain->GetConsensus();
        const auto& genesis = chain->GenesisBlock();
        Require(params.numoneta_historical, "wrong consensus mode");
        Require(CreateBaseChainParams(ChainType::MAIN)->RPCPort() == 23248, "historical RPC identity");
        Require(std::string{BITCOIN_CONF_FILENAME} == "numoneta.conf", "isolated config identity");
        Require(UA_NAME == "Numoneta", "peer user agent identity");
        Require(genesis.GetHash().GetHex() == "00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538", "genesis identity");
        Require(genesis.hashMerkleRoot.GetHex() == "86f66413faa11cb678541c8b635a42845cefe9951ed528fb20e0306be22500d2", "genesis merkle");
        Require(CheckProofOfWorkImpl(genesis.GetHash(), genesis.nBits, params), "genesis proof");
        Require(genesis.vtx.size() == 1 && genesis.vtx[0]->vout[0].nValue == 100, "genesis reward");
        Require(chain->GetDefaultPort() == 23247 && chain->DNSSeeds().empty() && chain->FixedSeeds().empty(), "historical discovery");
        Require(chain->Base58Prefix(CChainParams::PUBKEY_ADDRESS) == std::vector<unsigned char>{65}, "public prefix");
        Require(chain->Base58Prefix(CChainParams::SCRIPT_ADDRESS) == std::vector<unsigned char>{5}, "script prefix");
        Require(chain->Base58Prefix(CChainParams::SECRET_KEY) == std::vector<unsigned char>{193}, "key prefix");
        Require(params.nMinimumChainWork.IsNull() && params.defaultAssumeValid.IsNull(), "donor trust anchor");
        Require(params.DifficultyAdjustmentInterval() == 10, "historical interval");
        Require(HISTORICAL_MAX_MONEY == 200000000LL * COIN, "historical amount range");
        Require(MAX_MONEY == 555000000LL * COIN && MoneyRange(MAX_MONEY) && !MoneyRange(MAX_MONEY+1), "forward amount envelope");
        Require(MoneyLimitForHeight(true, false, 175169) == HISTORICAL_MAX_MONEY, "locked client limit");
        Require(MoneyLimitForHeight(true, true, 175168) == HISTORICAL_MAX_MONEY, "historical boundary limit");
        Require(MoneyLimitForHeight(true, true, 175169) == MAX_MONEY, "forward boundary limit");
        Require(!xnuva::amount::InRange(HISTORICAL_MAX_MONEY+1, MoneyLimitForHeight(true, true, 175168)), "historical oversize rejected");
        Require(xnuva::amount::InRange(HISTORICAL_MAX_MONEY+1, MoneyLimitForHeight(true, true, 175169)), "forward range admitted");
        Require(COINBASE_MATURITY == 20, "historical maturity");
        using xnuva::consensus_pow::PoWAlgorithm;
        Require(numoneta::RANDOMX_ACTIVATION_HEIGHT == 175169, "fixed revival height");
        Require(numoneta::PlannedPoW(0) == PoWAlgorithm::SHA256d, "historical genesis algorithm");
        Require(numoneta::PlannedPoW(175168) == PoWAlgorithm::SHA256d, "historical tip algorithm");
        Require(numoneta::PlannedPoW(175169) == PoWAlgorithm::RandomX, "planned revival algorithm");
        Require(!numoneta::HistoricalPoWAllowed(175169), "historical runtime must stay locked");
        Require(!numoneta::HistoricalPoWAllowed(-1), "negative height allowed");
        // Reuse the donor's already frozen RandomX V2 header vector.
        CBlockHeader header{};
        header.nVersion = 1;
        header.hashMerkleRoot = uint256{"fb923316be9e4f5db3467d8c2d159bb3a27fa9ba2c71703c078a0ea7ccb676e8"};
        header.nTime = 1788642000;
        header.nBits = 0x207fffff;
        header.nNonce = 0;
        const xnuva::RandomXSeed seed{0, uint256{"2d95b3b13732ae491122eaacd12098b297ddbb0180f0f6bdfaeee555be491aae"}};
        {
            xnuva::RandomXLightContextCache cache{1};
            const auto context = cache.Get(seed);
            Require(context->HashHeader(header).GetHex() == "80b59afe417178f46435a111204c14604d13971b812588e612597a50f9717085", "shared validation hash vector");
            Require(cache.Get(seed) == context, "shared cache reuse");
        }
        {
            xnuva::RandomXMiningHasher miner{seed};
            Require(miner.HashHeader(header).GetHex() == "80b59afe417178f46435a111204c14604d13971b812588e612597a50f9717085", "shared mining hash vector");
        }
        // Forward policy fixtures only: no production target or schedule selected.
        using namespace numoneta::candidate;
        using namespace numoneta::profundus;
        const Difficulty forward{params.powLimit, 0x1c0ffff0, 60, 3600};
        Require(!NextBits(175168, 1000, std::nullopt, forward), "historical forward target");
        Require(NextBits(175169, 1000, std::nullopt, forward) == forward.initial_bits, "first target");
        Require(NextBits(175169, 2000000000, std::nullopt, forward) == forward.initial_bits, "dormancy must not reset target");
        Require(!NextBits(175170, 1000, std::nullopt, forward), "missing revival anchor");
        Require(NextBits(175170, 1000, 1000, forward) == forward.initial_bits, "second target");
        Require(NextBits(175171, 1060, 1000, forward) == forward.initial_bits, "on schedule");
        Require(NextBits(175171, 4660, 1000, forward) == 0x1c1fffe0, "one half-life late");
        auto invalid = forward;
        invalid.initial_bits = 0;
        Require(!NextBits(175169, 1000, std::nullopt, invalid), "invalid target");
        invalid = forward; invalid.half_life = 0;
        Require(!NextBits(175169, 1000, std::nullopt, invalid), "invalid half life");
        const auto reward = OrdinarySubsidy(175169, HISTORICAL, 100 * ::COIN);
        Require(reward && reward->split.development == 5 * ::COIN &&
            reward->split.public_reward == 95 * ::COIN &&
            reward->cumulative_ordinary == HISTORICAL + 100 * ::COIN, "ordinary reward accounting");
        Require(!OrdinarySubsidy(175168, HISTORICAL, 100), "historical subsidy override");
        Require(!OrdinarySubsidy(175169, ORDINARY_CAP, 1), "reserve leakage");
        Require(!OrdinarySubsidy(175169, HISTORICAL, -1), "negative subsidy");
        Require(OrdinarySubsidy(175169, ORDINARY_CAP-1, 1)->cumulative_ordinary == ORDINARY_CAP, "exact cap");
        Require(OrdinarySubsidy(175170, ORDINARY_CAP, 0)->split.public_reward == 0, "no tail");
        Require(!MAINNET_ACTIVATION && !POS_ACTIVATION && !HRR_ACTIVATION, "activation lock");
        // Candidate provenance checks: only newly issued public subsidy originates eligibility.
        const auto producer = PreviewProducerValues(175169, HISTORICAL, 1000, 50);
        Require(producer && producer->producer.total == 1000 &&
            producer->producer.eligible == 950 && producer->development.total == 50 &&
            producer->development.eligible == 0, "producer eligibility");
        Require(!PreviewProducerValues(175169, HISTORICAL, 1000, -1), "negative fees");
        Require(!PreviewProducerValues(175168, HISTORICAL, 1000, 0), "historical eligibility");
        const auto fee_only = PreviewProducerValues(175170, ORDINARY_CAP, 0, 50);
        Require(fee_only && fee_only->producer.eligible == 0, "fee-only eligibility");
        numoneta::hrr::EntitlementId id{}; id[0] = 1;
        const numoneta::hrr::AccountingState before{{RESERVE, HISTORICAL, 0}, {}};
        const std::vector<numoneta::hrr::CandidateEntitlement> claims{
            {id, numoneta::hrr::Category::historical, 400}};
        const auto restitution = PreviewRestitutionValues(175169, before, claims);
        Require(restitution && restitution->outputs.size() == 1 &&
            restitution->outputs[0].total == 400 && restitution->outputs[0].eligible == 0 &&
            restitution->accounting.totals.restitution_issued == 400 &&
            before.totals.restitution_issued == 0, "restitution eligibility");
        Require(!PreviewRestitutionValues(175168, before, claims), "historical claim");
        Require(!PreviewRestitutionValues(175170, restitution->accounting,
            {{id, numoneta::hrr::Category::migration, 400}}), "cross-category claim replay");
        const std::vector<Value> mixed{producer->producer, producer->development,
            restitution->outputs[0], {500,0}};
        const std::vector<Amount> outputs{900, 1000};
        const auto transferred = Allocate(mixed, outputs);
        Require(transferred && (*transferred)[0].eligible == 900 &&
            (*transferred)[1].eligible == 50, "mixed eligibility conservation");
        const auto fees_burn = Allocate(mixed, std::vector<Amount>{300});
        Require(fees_burn && (*fees_burn)[0].eligible == 300, "eligible fees cannot reappear");
        const auto old_only = Allocate(std::vector<Value>{{500,0}, {400,0}, {50,0}},
            std::vector<Amount>{900});
        Require(old_only && (*old_only)[0].eligible == 0, "ineligible value laundering");
        // Exercise the actual native difficulty and proof entry points.
        Require(!params.numoneta_forward && params.numoneta_forward_initial_bits == 0x1f07ffff &&
            params.numoneta_forward_spacing == 120 && params.numoneta_forward_half_life == 43200,
            "staged donor settings; release remains locked");
        auto lab = params;
        lab.numoneta_forward = true; // test copy only, never global Main()
        lab.numoneta_forward_pow_limit = uint256{"7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"};
        lab.numoneta_forward_initial_bits = 0x207fffff;
        constexpr uint256 boundary_id{numoneta::historical::TIP};
        constexpr uint256 seed_id{11};
        std::deque<CBlockIndex> branch;
        for (int i = 0; i <= numoneta::historical::TIP_HEIGHT; ++i) {
            Append(branch, 1000, 1, 0x1d00ffff);
            branch.back().phashBlock = &seed_id;
        }
        auto& boundary = branch.back();
        boundary.phashBlock = &boundary_id;
        CBlockHeader candidate{};
        candidate.hashPrevBlock = boundary_id;
        candidate.nVersion = 1;
        candidate.nTime = 1120;
        candidate.nBits = GetNextWorkRequired(&boundary, &candidate, lab);
        Require(candidate.nBits == lab.numoneta_forward_initial_bits, "native first target");
        Require(GetNextWorkRequired(&boundary, &candidate, params) == 0, "locked target");
        Require(PermittedDifficultyTransition(lab, 175169, boundary.nBits, candidate.nBits),
            "native presync target");
        Require(!PermittedDifficultyTransition(params, 175169, boundary.nBits, candidate.nBits),
            "locked presync");
        const auto forward_seed = xnuva::ResolveRandomXSeed(&boundary);
        Require(forward_seed && forward_seed->height == 174080 && forward_seed->block_id == seed_id, "existing lagged seed");
        xnuva::RandomXSequentialSeedTracker tracker{boundary};
        Require(tracker.SeedForNext() == forward_seed, "existing sequential seed agrees");
        xnuva::RandomXLightContextCache forward_cache{1};
        const auto ctx = forward_cache.Get(*forward_seed);
        const auto target = DeriveTarget(candidate.nBits, lab.numoneta_forward_pow_limit);
        Require(target.has_value(), "fixture target");
        bool found = false;
        for (uint32_t nonce = 0; nonce < 128; ++nonce) {
            candidate.nNonce = nonce;
            if (UintToArith256(ctx->HashHeader(candidate)) <= *target) {
                found = true;
                break;
            }
        }
        Require(found, "bounded fixture mining");
        using ProofResult = xnuva::PoWValidationResult;
        Require(xnuva::ValidateProofOfWork(candidate, &boundary, lab, forward_cache) ==
            ProofResult::VALID, "native forward proof");
        Require(xnuva::ValidateProofOfWork(candidate, &boundary, params, forward_cache) ==
            ProofResult::INVALID, "historical runtime still locked");
        const auto first_id = candidate.GetHash();
        Append(branch, candidate.nTime, 1, candidate.nBits);
        branch.back().phashBlock = &first_id;
        Require(GetNextWorkRequired(&branch.back(), &candidate, lab) == candidate.nBits,
            "native ASERT anchor");
        Require(tracker.Advance(candidate) && tracker.SeedForNext() == xnuva::ResolveRandomXSeed(&branch.back()),
            "sequential and indexed seed agree");
        boundary.phashBlock = &seed_id;
        Require(GetNextWorkRequired(&branch.back(), &candidate, lab) == 0, "wrong boundary target");
        Require(xnuva::ValidateProofOfWork(candidate, &boundary, lab, forward_cache) ==
            ProofResult::INVALID, "wrong boundary proof");
        // Exercise the same cap/payout helpers consumed by ConnectBlock and BlockAssembler.
        Require(!ForwardReward(175169, params), "production monetary settings locked");
        auto monetary = params;
        monetary.numoneta_forward = true;
        monetary.numoneta_six_phase_emission = false; // retained synthetic halving fixture
        monetary.numoneta_initial_subsidy = 1000;
        monetary.numoneta_subsidy_interval = 2;
        Require(!ForwardReward(175169, monetary), "missing developer recipient");
        monetary.numoneta_development_script = {0x51}; // synthetic OP_TRUE; never mainnet
        const auto first_reward = ForwardReward(175169, monetary);
        Require(first_reward && first_reward->split.public_reward == 950 &&
            first_reward->split.development == 50, "native development split");
        const auto half_reward = ForwardReward(175171, monetary);
        Require(half_reward && half_reward->split.public_reward == 475 &&
            half_reward->cumulative_ordinary == HISTORICAL + 2500, "native halving accounting");
        const auto capped = ScheduledOrdinarySubsidy(175170, FUTURE - 1, 2);
        Require(capped && capped->split.public_reward == 1 &&
            capped->cumulative_ordinary == ORDINARY_CAP, "last partial ordinary subsidy");
        const auto exhausted = ScheduledOrdinarySubsidy(175171, FUTURE - 1, 2);
        Require(exhausted && exhausted->split.public_reward == 0 &&
            exhausted->split.development == 0, "no reserve leakage or tail");
        Require(!ScheduledOrdinarySubsidy(175169, 1000, 0), "invalid interval");
        CMutableTransaction cb;
        cb.vin.resize(1);
        cb.vin[0].prevout.SetNull();
        cb.vout.emplace_back(950, CScript() << OP_TRUE);
        const auto recipient = DevelopmentScript(monetary);
        Require(recipient && !CheckDevelopmentPayout(CTransaction(cb), *first_reward, *recipient),
            "missing payout refused");
        cb.vout.emplace_back(50, *recipient);
        Require(CheckDevelopmentPayout(CTransaction(cb), *first_reward, *recipient), "exact payout");
        cb.vout[1].nValue = 49;
        Require(!CheckDevelopmentPayout(CTransaction(cb), *first_reward, *recipient), "short payout refused");
        cb.vout[1].nValue = 50;
        cb.vout[1].scriptPubKey = CScript() << OP_FALSE;
        Require(!CheckDevelopmentPayout(CTransaction(cb), *first_reward, *recipient), "wrong recipient refused");
        TestDifficulty(params);
        TestLegacyActivation(params);
        std::cout << "PASS: native historical genesis, identity, amount, difficulty and BIP9 contracts\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
