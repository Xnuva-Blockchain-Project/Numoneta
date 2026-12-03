# NUMT-AUDIT-01 — Historical supply reconciliation

Date: 2026-12-03. Evidence: operator-provided read-only RPC transcript from the Contabo secondary archival node (amltoken-secondary.service), not independently executed by the document author.

## Observations
- Height: 175168.
- Genesis verified: 00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538.
- Tip verified before and after query: 000000008be329b7f5186e61c86367ece62db781374cc7c4fee46ba296b40025.
- gettxoutsetinfo height and bestblock match.
- transactions: 177886; txouts: 177933.
- hash_serialized_2: 934e967cf542f38b0f4dfbd0b939d3b9789b288027efed0303adef187d91674a.
- total_amount: 145000000.17516700 ABTC.

## Reconciliation
Historical recovery documents identify a block-1 subsidy of 145000000 coins and ordinary subsidy of 100 atomic units (0.00000100 coin). Heights 2–175168 inclusive number 175167. Maximum ordinary subsidy through the adopted boundary is 0.17516700. The calculated upper bound excluding the unspendable genesis output is 145000000.17516700, exactly equal to the reported UTXO total. The genesis serialized output is separately 100 atomic units; this audit excludes it on the inherited Bitcoin-style unspendable genesis convention, which must be confirmed in native replay.

Result: PASS for snapshot identity and UTXO reconciliation against the recovered subsidy rules. This is not an independent transaction-by-transaction issuance audit or proof of circulating supply; verify subsidy and all other issuance paths, genesis treatment, fee accounting and native consensus replay before activation.

## Provisional Profundus allocation (superseded)

**Policy update:** the original figures below are retained as audit history. The later approved engineering direction is 555,000,000 NUMT lifetime cap, 255,000,000 conditional unissued restitution reserve and unchanged 300,000,000 ordinary ceiling. See [Selective staking and supply policy](SELECTIVE_STAKING.md). Neither proposal is active native consensus. Historical audit observations and ordinary headroom are unchanged.
- Absolute lifetime cap: 500000000 NUMT.
- Indefinitely unissued conditional restitution allowance: 200000000 NUMT (HRR-A authenticated post-boundary history; HRR-B proven AMLToken-to-AML Bitcoin migration entitlement).
- Ordinary issuance ceiling: 300000000 NUMT.
- Conservative remaining ordinary mining headroom under the audited assumptions: 154999999.82483300 NUMT.
- No new developer premine; no reserve issuance at launch; no transfer of unused reserve to mining or treasury.

The reconciliation supports retaining the proposed cap and reserve, subject to emission/security modelling and final consensus approval. No block reward, activation height, reserve issuance or production release is authorised by this audit.

Sources: [Historical chain recovery](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/main/docs/HISTORICAL_CHAIN_RECOVERY.md), [Genesis reproduction](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/main/docs/GENESIS_REPRODUCTION.md).
