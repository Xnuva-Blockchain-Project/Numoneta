// SPDX-License-Identifier: MIT
// Historical hash_serialized_2 compatibility. Based on AMLCore's MIT-licensed
// src/rpc/blockchain.cpp at 8b821d120b6331cb9ac83c764863e032f567b776.
// Copyright (c) The Bitcoin Core developers.
#include <numoneta/replay_evidence.h>
#include <chain.h>
#include <coins.h>
#include <hash.h>
#include <logging.h>
#include <serialize.h>
#include <sync.h>
#include <txdb.h>
#include <validation.h>

#include <map>

namespace numoneta {
bool ReportHistoricalReplay(ChainstateManager& chainman, bool genesis_only)
{
    LOCK(cs_main);
    const auto* tip = chainman.ActiveTip();
    if (!tip || !chainman.GetConsensus().numoneta_historical) return false;
    BlockValidationState state;
    auto& chainstate = chainman.ActiveChainstate();
    if (!chainstate.FlushStateToDisk(state, FlushStateMode::FORCE_FLUSH)) return false;
    auto cursor = chainstate.CoinsDB().Cursor();
    if (!cursor || cursor->GetBestBlock() != tip->GetBlockHash()) return false;

    HashWriter writer;
    writer << cursor->GetBestBlock();
    Txid previous{};
    std::map<uint32_t, Coin> outputs;
    uint64_t transactions{0}, count{0};
    CAmount total{0};
    auto flush = [&]() -> bool {
        if (outputs.empty()) return true;
        writer << previous;
        const auto& first = outputs.begin()->second;
        const uint32_t height_code = (first.nHeight << 1) + first.fCoinBase;
        writer << VARINT(height_code);
        ++transactions;
        for (const auto& [index, coin] : outputs) {
            if (index == UINT32_MAX || coin.IsSpent() || !xnuva::amount::InRange(coin.out.nValue, HISTORICAL_MAX_MONEY)) return false;
            if (coin.nHeight != first.nHeight || coin.fCoinBase != first.fCoinBase) return false;
            const auto sum = xnuva::amount::CheckedAdd(total, coin.out.nValue, HISTORICAL_MAX_MONEY);
            if (!sum) return false;
            const uint32_t position = index + 1;
            const uint64_t value = static_cast<uint64_t>(coin.out.nValue);
            writer << VARINT(position) << coin.out.scriptPubKey << VARINT(value);
            total = *sum;
            ++count;
        }
        const uint32_t end{0};
        writer << VARINT(end);
        outputs.clear();
        return true;
    };
    while (cursor->Valid()) {
        COutPoint key;
        Coin coin;
        if (!cursor->GetKey(key) || !cursor->GetValue(coin)) return false;
        if (!outputs.empty() && key.hash != previous && !flush()) return false;
        previous = key.hash;
        if (!outputs.emplace(key.n, std::move(coin)).second) return false;
        cursor->Next();
    }
    if (!flush()) return false;
    const auto digest = writer.GetHash().GetHex();
    const auto chainwork = tip->nChainWork.GetHex();
    const auto hash = tip->GetBlockHash().GetHex();
    const auto genesis = chainman.ActiveChain()[0]->GetBlockHash().GetHex();
    LogInfo("NUMT_REPLAY height=%d genesis=%s tip=%s chainwork=%s transactions=%llu outputs=%llu amount_atomic=%lld hash_serialized_2=%s",
            tip->nHeight, genesis, hash, chainwork,
            static_cast<unsigned long long>(transactions), static_cast<unsigned long long>(count),
            static_cast<long long>(total), digest);
    if (genesis_only) {
    // The historical genesis reward is deliberately absent from the UTXO set.
    const bool match = tip->nHeight == 0 &&
        genesis == "00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538" &&
        hash == genesis &&
        chainwork == "0000000000000000000000000000000000000000000000000000000100010001" &&
        transactions == 0 && count == 0 && total == 0 &&
        digest == "db6fbc8f4eedbca48a99cab34b5a835c285ff4e38a547e8397171d86b0682596";
    LogInfo("NUMT_REPLAY_SMOKE_RESULT=%s", match ? "PASS" : "FAIL");
    return match;
    }
    const bool match = tip->nHeight == 175168 &&
        genesis == "00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538" &&
        hash == "000000008be329b7f5186e61c86367ece62db781374cc7c4fee46ba296b40025" &&
        chainwork == "00000000000000000000000000000000000000000000000000048f2b9dfa1d51" &&
        transactions == 177886 && count == 177933 && total == 14500000017516700LL &&
        digest == "934e967cf542f38b0f4dfbd0b939d3b9789b288027efed0303adef187d91674a";
    // Shield compatibility is also checked by native admission at the
    // first forward block. Report the same exact reserved format here.
    uint64_t stake_marker_collisions{0};
    for (const auto* index = tip; index; index = index->pprev) {
        if (static_cast<uint32_t>(index->nVersion) & (uint32_t{1} << 26)) {
            ++stake_marker_collisions;
            LogInfo("NUMT_HISTORICAL_STAKE_MARKER_COLLISION height=%d version=%d hash=%s",
                    index->nHeight, index->nVersion, index->GetBlockHash().GetHex());
        }
    }
    LogInfo("NUMT_HISTORICAL_STAKE_MARKER headers=%d collisions=%llu canonical_replay=%s",
            tip->nHeight + 1, static_cast<unsigned long long>(stake_marker_collisions), match ? "PASS" : "FAIL");
    LogInfo("NUMT_REPLAY_RESULT=%s", match ? "PASS" : "FAIL");
    return match;
}
} // namespace numoneta
