// Copyright (c) 2017-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <consensus/tx_check.h>

#include <consensus/amount.h>
#include <consensus/tx_structure.h>
#include <primitives/transaction.h>
#include <consensus/validation.h>

bool CheckTransactionAmounts(const CTransaction& tx, TxValidationState& state, CAmount limit)
{
    // Check for negative or overflow output values (see CVE-2010-5139)
    switch (xnuva::tx::CheckOutputAmounts(tx.vout, [](const CTxOut& out) { return out.nValue; }, limit)) {
    case xnuva::tx::OutputResult::negative:
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-vout-negative");
    case xnuva::tx::OutputResult::individual_limit:
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-vout-toolarge");
    case xnuva::tx::OutputResult::total_limit:
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-txouttotal-toolarge");
    case xnuva::tx::OutputResult::valid:
        break;
    }
    return true;
}

bool CheckTransaction(const CTransaction& tx, TxValidationState& state)
{
    // Basic checks that don't depend on any context
    if (tx.vin.empty())
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-vin-empty");
    if (tx.vout.empty())
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-vout-empty");
    // Size limits (this doesn't take the witness into account, as that hasn't been checked for malleability)
    if (::GetSerializeSize(TX_NO_WITNESS(tx)) * WITNESS_SCALE_FACTOR > MAX_BLOCK_WEIGHT) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-oversize");
    }

    if (!CheckTransactionAmounts(tx, state, MAX_MONEY)) return false;

    // Check for duplicate inputs (see CVE-2018-17144)
    // While Consensus::CheckTxInputs does check if all inputs of a tx are available, and UpdateCoins marks all inputs
    // of a tx as spent, it does not check if the tx has duplicate inputs.
    // Failure to run this check will result in either a crash or an inflation bug, depending on the implementation of
    // the underlying coins database.
    if (!xnuva::tx::UniqueInputs(tx.vin, [](const CTxIn& in) -> const COutPoint& { return in.prevout; })) {
        return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-inputs-duplicate");
    }

    if (tx.IsCoinBase())
    {
        if (tx.vin[0].scriptSig.size() < 2 || tx.vin[0].scriptSig.size() > 100)
            return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-cb-length");
    }
    else
    {
        for (const auto& txin : tx.vin)
            if (txin.prevout.IsNull())
                return state.Invalid(TxValidationResult::TX_CONSENSUS, "bad-txns-prevout-null");
    }

    return true;
}
