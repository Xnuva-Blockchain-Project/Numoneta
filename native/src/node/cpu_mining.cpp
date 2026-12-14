// SPDX-License-Identifier: MIT
#include <node/cpu_mining.h>
#include <chain.h>
#include <chainparams.h>
#include <consensus/merkle.h>
#include <node/miner.h>
#include <node/context.h>
#include <net.h>
#include <common/args.h>
#include <util/time.h>
#include <pow.h>
#include <random.h>
#include <rpc/blockchain.h>
#include <script/script.h>
#include <xnuva/randomx_context.h>
#include <xnuva/shared_randomx_adapter.h>
#include <xnuva/pow_validation.h>
#include <xnuva/chain_identity_guard.h>
#include <numoneta/forward_policy.h>
#include <numoneta/historical.hpp>
#include <util/chaintype.h>
#include <util/signalinterrupt.h>
#include <validation.h>
#include <xnuva/mining/engine.h>
#include <xnuva/resilience/controller.h>
#include <atomic>
#include <limits>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>

namespace node {
namespace {
using namespace xnuva::mining;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr uint256 REGTEST_GENESIS{"2d95b3b13732ae491122eaacd12098b297ddbb0180f0f6bdfaeee555be491aae"};

// Follow Aurzola's separation of live connection checks and chain locking.
// Historical Numoneta mining is forbidden; production remains gated.
bool MiningReady(NodeContext& node, const uint256* expected_parent = nullptr)
{
    if (!node.chainman || !node.args || node.chainman->m_interrupt) return false;
    auto& chain = *node.chainman;
    const auto type = chain.GetParams().GetChainType();
    const auto& params = chain.GetConsensus();
    const bool test = type == ChainType::REGTEST && params.hashGenesisBlock == REGTEST_GENESIS;
    if (!test) {
        if (type != ChainType::MAIN || !params.numoneta_historical ||
            params.hashGenesisBlock != uint256{numoneta::historical::GENESIS} ||
            !params.numoneta_forward || !node.args->GetBoolArg("-enablemainnetmining", false) ||
            !node.connman || !node.connman->GetNetworkActive() ||
            node.connman->GetNodeCount(ConnectionDirection::Both) == 0) return false;
    }
    LOCK(cs_main);
    if (!test) {
        // Central immutable-identity check retains the production interlock.
        try { xnuva::security::EnforceMainnetChainIdentityLocked(chain); }
        catch (const std::runtime_error&) { return false; }
    }
    const auto* tip = chain.ActiveChain().Tip();
    if (!test && xnuva::security::NumonetaRevivalBoundaryLocked(chain)) {
        return (!expected_parent || tip->GetBlockHash()==*expected_parent) &&
            xnuva::security::NumonetaRevivalBootstrapReadyLocked(node,chain);
    }
    namespace resilience = xnuva::resilience;
    resilience::Snapshot snapshot;
    // This adapter is exclusively a local regtest fixture. These three
    // fields represent the fixture exemption from live-network connectivity,
    // wall-clock freshness and IBD requirements, NOT observed peer evidence.
    // Never reuse this projection on a public network.
    snapshot.connected = true; // verified peer or exact local regtest
    snapshot.fresh_tip = test || (tip && tip->GetBlockTime() >= GetTime()-2*60*60);
    snapshot.initial_download = !test && chain.IsInitialBlockDownload();
    snapshot.chain_identity_valid = true; // exact identity checks above
    snapshot.loading = chain.m_blockman.LoadingBlocks();
    // ConnectBlock deliberately skips scripts for the unspendable genesis.
    // Accept only the exact connected regtest genesis at height zero, with
    // native transaction validity and a matching UTXO best-block marker.
    // Every post-genesis parent still requires full script validity.
    const bool connected_genesis = tip && tip->phashBlock &&
        tip->nHeight == 0 && tip->pprev == nullptr &&
        tip->GetBlockHash() == REGTEST_GENESIS &&
        tip->IsValid(BLOCK_VALID_TRANSACTIONS) &&
        chain.ActiveChainstate().CoinsTip().GetBestBlock() == REGTEST_GENESIS;
    snapshot.scripts_valid = tip && tip->phashBlock &&
        (tip->IsValid(BLOCK_VALID_SCRIPTS) || connected_genesis);
    snapshot.active_tip_is_best_header = tip && tip == chain.m_best_header;
    snapshot.template_matches_current_parent = tip && tip->phashBlock &&
        (!expected_parent || tip->GetBlockHash() == *expected_parent);
    // No recovery permission and no assertion of peer corroboration.
    if (!test && (!tip || tip->nHeight < numoneta::historical::TIP_HEIGHT ||
        tip->nHeight == std::numeric_limits<int>::max() ||
        !numoneta::candidate::ForwardReward(tip->nHeight+1, params))) return false;
    return resilience::decide(resilience::Intent::mine, snapshot) ==
        resilience::Decision::mine_normal;
}

struct Candidate final : Work {
    CBlock block;
    xnuva::RandomXSeed seed{};
    Clock::time_point created;
};

class NativeAdapter final : public Adapter {
    ChainstateManager& chain;
    NodeContext& context;
    CScript reward;
    unsigned threads;
    std::shared_ptr<const Candidate> current;
    std::optional<xnuva::RandomXSeed> worker_seed;
    std::unique_ptr<xnuva::shared_adapter::LightContext> shared_hasher;
    std::atomic<CAmount> accepted_coinbase_value{0};
public:
    NativeAdapter(NodeContext& node, const CScript& script, unsigned count)
        : chain(*node.chainman), context(node),
          reward(script), threads(count) {}

    CAmount rewards() const { return accepted_coinbase_value.load(); }

    std::shared_ptr<const Work> acquire(std::optional<std::string> exhausted, std::stop_token stop) override
    {
        if (stop.stop_requested() || !MiningReady(context)) return {};
        {
            LOCK(cs_main);
            auto* tip=chain.ActiveChain().Tip();
            if (!tip) return {};
            if (current && current->block.hashPrevBlock==tip->GetBlockHash() &&
                (!exhausted || *exhausted!=current->id) && Clock::now()-current->created<10s)
                return current;
        }
        current.reset();
        BlockAssembler::Options options;
        options.coinbase_output_script=reward;
        options.include_dummy_extranonce=true;
        options.numoneta_bootstrap_authorized=[this] {
            return xnuva::security::NumonetaRevivalBootstrapReadyLocked(context,chain);
        };
        ApplyArgsManOptions(*context.args,options);
        std::unique_ptr<CBlockTemplate> t;
        try {
            t=BlockAssembler{chain.ActiveChainstate(),context.mempool.get(),options}.CreateNewBlock();
        } catch (const xnuva::security::MiningReadinessUnavailable&) {
            // Follow Uminta: empty work pauses the shared engine and retries.
            // Never catch general runtime errors here; genuine failures fault.
            return {};
        }
        if (!t || stop.stop_requested() || chain.m_interrupt) return {};
        auto next=std::make_shared<Candidate>();
        next->block=t->block;
        {
            LOCK(cs_main);
            auto* tip=chain.ActiveChain().Tip();
            if (!tip || tip->GetBlockHash()!=next->block.hashPrevBlock) return {};
            auto seed=xnuva::ResolveRandomXSeed(tip);
            if (!seed) throw std::runtime_error("invalid contextual RandomX seed");
            next->seed=*seed;
            next->algorithm="RandomX V2";
        }
        // Change the coinbase extranonce for every new nonce search space.
        auto random=GetRandHash();
        CMutableTransaction coinbase{*next->block.vtx.at(0)};
        coinbase.vin.at(0).scriptSig << std::vector<unsigned char>(random.begin(),random.end());
        next->block.vtx[0]=MakeTransactionRef(std::move(coinbase));
        next->block.hashMerkleRoot=BlockMerkleRoot(next->block);
        next->block.nNonce=0;
        next->block.fChecked=false;
        next->block.m_checked_merkle_root=false;
        next->block.m_checked_witness_commitment=false;
        next->id=next->block.GetHash().GetHex();
        // One centrally qualified immutable cache per seed, isolated VM
        // per scheduler worker. Native validation remains independent.
        if (!worker_seed || next->seed < *worker_seed || *worker_seed < next->seed) {
            shared_hasher.reset();
            worker_seed.reset();
            if (stop.stop_requested() || chain.m_interrupt) return {};
            shared_hasher=std::make_unique<xnuva::shared_adapter::LightContext>(
                next->seed,xnuva::randomx_foundation::LightMode::Recommended,threads);
            worker_seed=next->seed;
        }
        auto reference=chain.m_blockman.RandomXContexts().Get(next->seed);
        const auto expected=reference->HashHeader(next->block);
        for (unsigned w=0;w<threads;++w)
            if (shared_hasher->HashHeader(next->block,w)!=expected)
                throw std::runtime_error("shared mining/native validation digest mismatch");
        // Preparation can take time. Re-evaluate readiness against the exact parent.
        if (stop.stop_requested() || !MiningReady(context, &next->block.hashPrevBlock)) return {};
        next->created=Clock::now();
        current=next;
        return next;
    }

    bool hash(const Work& work,std::uint32_t nonce,unsigned worker,std::stop_token stop) override
    {
        if (stop.stop_requested() || chain.m_interrupt) return false;
        const auto& job=static_cast<const Candidate&>(work);
        CBlockHeader header=static_cast<const CBlockHeader&>(job.block);
        header.nNonce=nonce;
        auto proof=shared_hasher->HashHeader(header,worker);
        auto params = chain.GetConsensus();
        if (params.numoneta_historical) {
            if (!params.numoneta_forward) return false;
            params.powLimit = params.numoneta_forward_pow_limit;
        }
        return CheckProofOfWork(proof,header.nBits,params);
    }

    Submission submit(const Work& work,std::uint32_t nonce,std::stop_token stop) override
    {
        const auto& job=static_cast<const Candidate&>(work);
        CBlock block=job.block;
        block.nNonce=nonce;
        if (stop.stop_requested() || !MiningReady(context, &block.hashPrevBlock)) return Submission::stale;
        {
            LOCK(cs_main);
            auto* tip=chain.ActiveChain().Tip();
            if (!tip || tip->GetBlockHash()!=block.hashPrevBlock) return Submission::stale;
        }
        const CBlockIndex* parent=WITH_LOCK(cs_main, return chain.m_blockman.LookupBlockIndex(block.hashPrevBlock));
        if (!parent) return Submission::stale;
        if (xnuva::ValidateProofOfWork(block,parent,chain.GetConsensus(),chain.m_blockman.RandomXContexts()) != xnuva::PoWValidationResult::VALID)
            throw std::runtime_error("local proof mismatch");
        if (stop.stop_requested() || !MiningReady(context, &block.hashPrevBlock)) return Submission::stale;
        const auto id=block.GetHash();
        const CAmount coinbase_value=block.vtx.at(0)->vout.at(0).nValue;
        {
            LOCK(cs_main);
            const auto* tip = chain.ActiveChain().Tip();
            if (!tip || tip->GetBlockHash() != block.hashPrevBlock) return Submission::stale;
        }
        // The local proof was independently checked above. The existing
        // ProcessNewBlock path still performs contextual consensus validation.
        const auto expected=block.hashPrevBlock;
        const auto admission=[&] {
            AssertLockHeld(cs_main);
            const auto* tip=chain.ActiveChain().Tip();
            if (stop.stop_requested() || chain.m_interrupt || !tip || tip->GetBlockHash()!=expected) return false;
            if (xnuva::security::NumonetaRevivalBoundaryLocked(chain))
                return xnuva::security::NumonetaRevivalBootstrapReadyLocked(context,chain);
            return true;
        };
        if (!chain.ProcessNewBlock(std::make_shared<const CBlock>(std::move(block)),
                                   /*force_processing=*/true, /*min_pow_checked=*/true, nullptr,admission))
            return Submission::rejected;
        LOCK(cs_main);
        auto* tip=chain.ActiveChain().Tip();
        if (!tip || tip->GetBlockHash()!=id) return Submission::stale;
        accepted_coinbase_value.fetch_add(coinbase_value);
        return Submission::accepted;
    }
};
}

bool CpuMiningReady(NodeContext& node) { return MiningReady(node); }

std::optional<CpuMiningNetworkStatus> GetCpuMiningNetworkStatus(NodeContext& node)
{
    if (!node.chainman) return std::nullopt;
    TRY_LOCK(cs_main, lock);
    if (!lock) return std::nullopt;
    const auto* tip=node.chainman->ActiveChain().Tip();
    if (!tip) return std::nullopt;
    return CpuMiningNetworkStatus{tip->nHeight, GetDifficulty(*tip),
        GetBlockSubsidy(tip->nHeight+1,node.chainman->GetConsensus())};
}

struct CpuMiningSession::Impl {
    std::shared_ptr<NativeAdapter> adapter;
    Engine engine;
    std::jthread stopper;
    std::atomic<bool> stopping{false};
    std::atomic<bool> finished{false};
};

CpuMiningSession::CpuMiningSession(NodeContext& node,const CScript& reward,unsigned threads)
    : m_impl(std::make_unique<Impl>())
{
    if (!MiningReady(node) || reward.empty() || threads<1 || threads>16)
        throw std::runtime_error("Numoneta CPU mining requires a qualified network, ready node and reward destination");
    m_impl->adapter=std::make_shared<NativeAdapter>(node,reward,threads);
    m_impl->engine.start(m_impl->adapter,{threads,32,250ms});
}
CpuMiningSession::~CpuMiningSession()
{
    if (m_impl->stopper.joinable()) m_impl->stopper.join();
    else m_impl->engine.stop();
}
void CpuMiningSession::requestStop()
{
    if (m_impl->stopping.exchange(true)) return;
    auto* p=m_impl.get();
    try {
        p->stopper=std::jthread([p]{
            p->engine.stop();
            p->finished.store(true);
        });
    } catch (...) {
        p->stopping.store(false);
        throw;
    }
}
CpuMiningStatus CpuMiningSession::status() const
{
    auto s=m_impl->engine.status();
    CpuMiningStatus result;
    switch(s.state) {
        case State::stopped: result.state="Stopped"; break;
        case State::starting: result.state="Preparing"; break;
        case State::waiting: result.state="Waiting"; break;
        case State::hashing: result.state="Mining"; break;
        case State::faulted: result.state="Mining error"; break;
    }
    result.algorithm=s.algorithm;
    result.hashes=s.hashes;
    result.accepted=s.accepted;
    result.rejected=s.rejected;
    result.stale=s.stale;
    result.accepted_coinbase_value=m_impl->adapter->rewards();
    result.hashes_per_second=s.hashes_per_second;
    result.stopping=m_impl->stopping.load();
    result.finished=m_impl->finished.load() || s.state==State::faulted;
    return result;
}
}
