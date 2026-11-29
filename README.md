# Numoneta (NUMT) — Transition Release 1 foundation

**Status: planning / preservation; no production activation authorised.**

This repository consolidates the sixth independent XNUVA Blockchain Project currency proposal in [issue #5](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/issues/5). It imports the planning foundation from the [AMLToken-Revival development branch](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/tree/modernisation/numoneta-transition-release-1), based on historical evidence commit `0156ba0e239a516471298b5cf8bb1eb055919f12`. AMLToken-Revival remains the historical preservation and evidence repository; Numoneta is the independent future engineering repository, not a new chain or token.

## Identity
- Numoneta (NUMT), Numoneta Core; antique bronze; smallest denomination Princep.
- Derived from Roman monetary terms nummus and moneta. Eight letters are a deliberate exception to the seven-letter naming preference.
- Formal trademark, ticker and domain clearance remains outstanding.

## Immutable historical evidence
Same genesis, same authenticated historical ledger, same ownership. Preserve original serialized blocks, addresses and keys; do not recreate balances or mine replacement history. The authenticated recovered snapshot is height 175168, not necessarily the last historical block. See [chain identity](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/CHAIN_IDENTITY.md), [evidence register](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/EVIDENCE_REGISTER.md), [historical recovery](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/HISTORICAL_CHAIN_RECOVERY.md) and [independent reproduction](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/INDEPENDENT_REPRODUCTION.md).

Historical PoW is SHA256d, not RandomX. Historical monetary limits and subsidy rules must remain valid at historical heights. No confiscation, additional premine or preferential allocation. The original authorised-peer control is not a feature of the decentralised revival. See [network policy](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/NETWORK_REVIVAL_POLICY.md).

## Future monetary policy (research only)
Research a 500 million maximum supply versus a revised mining schedule retaining the 200 million historical monetary limit. All incremental subsidy issuance through open CPU-accessible mining, with declining, predictable rewards and explicit cumulative cap enforcement. The original 145 million block-1 allocation is not proof of current circulating supply, ownership, spendability or complete issuance. Do not assume lost funds may be reclaimed. No activation height, reward amount, decay interval or RandomX seed parameters have been approved. No price or liquidity is promised.

The JSON manifest is a non-executable evidence and proposal record. The offline supply model is research arithmetic, not consensus code and does not select an emission schedule.

## Development sequence
1. **NUMT-001:** locate exact clean reconstructed source and historical block artifact on project machines; record SHA-256, Git state, licence/attribution, build instructions and evidence provenance. Preserve originals read-only. Compare existing reconstruction branch against main without overwriting documentation.
2. **NUMT-002:** publish permitted reproducibility artifacts, verify genesis/tip and complete independent full replay. Investigate candidate later history, without assuming length proves authenticity.
3. **NUMT-003:** audit original subsidy, block-1 allocation, all issuance paths, UTXO supply and historical wallet compatibility; distinguish issued, unspent, burned and unknown balances. Preserve the historical consensus implementation.
4. **NUMT-004:** establish modern C++ core baseline on separate experimental source history; integrate pinned shared RandomX, mining, localisation, wallet, testing and packaging components only after compatibility review. Retain project ownership of roadmap and selectively port upstream security fixes with tests.
5. **NUMT-005:** specify candidate monetary and RandomX rules, activation and legacy-peer compatibility, exact integer rounding, overflow protection, reorgs and cumulative cap enforcement; public review and explicit approval required before production activation.
6. **NUMT-006:** isolated functional qualification, then rebrand and requalify; preserve upstream history/licences and historical wallet/address compatibility. Princep presentation must not change historical base units.
7. **NUMT-007:** Golden Standard release gates: historical replay, independent P2P acceptance, wallet credit/accounting, spend/restart/restore, mining regression, adverse conditions, cross-machine qualification, treasury integration if applicable and 24–48h sustained operation. Release only with recorded evidence and explicit approval.

Current five-currency modernisation priorities remain unchanged. All six ledgers remain independent; consolidate engineering maintenance through modularisation.

## Local offline checks
From this directory run `python3 -m unittest -v test_supply_model.py`. No node, wallet, network or consensus code is touched.

The public repository evidence states the exact clean reconstruction source and historical block file still require durable publication. This repository does not claim to contain or reproduce them. See the [Golden Standard Handbook](https://github.com/Xnuva-Blockchain-Project/Golden-Standard-Modernisation).

## Licensing and attribution

New project-owned foundation code is released under the repository's MIT licence. Preserve inherited copyright notices and applicable licences when importing Bitcoin Core and other components. The exact original AMLToken-specific licence is unverified; do not publish uncertain third-party code without review.
