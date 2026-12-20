# Beta-STD-04A — Derivative rocket reconciliation and qualified IPC/P2P baseline

Date: 2026-12-20. Owner direction: reconcile standardisation first; refer completed programme to Dot at the end. Isolated engineering candidates only. No main or existing development/beta changes, Alpha tag changes, deployments or live data access.

## Reference and derivative pins

Aurzola PoW assembled reference: `2f6b68e56029d58902afffc132cf09d436014563`; Uminta hybrid assembled reference: `e5b89cdc00936aee4b2b0a4fd37f45e2ec4cf2ae`. Earlier reference STD-02A native campaigns both passed at `14245ac75b4d186951628d2ef2e325ee301f2406` and `57d5923393522b31bc865a453076b793f87829cf` (runs 50659296918, 50659300473). STD-03 assembled runs 50662409634 and 50662411527 are still underway at this reconciliation checkpoint. Therefore only already reference-qualified STD-02A changes are staged in derivative native sources. STD-02B–H adaptations are inventoried, not propagated.

| Derivative | Preferred reference | Exact Beta baseline | Native root |
| --- | --- | --- | --- |
| Denzuve | Aurzola | `b52118de4a57451697c975250fceff32f47f0ddc` | `denzuve-core/src` |
| Duprezo | Aurzola | `1168f48509e54ab75a957b0489b812a8bc5ffbfe` | `src` |
| Asveru | Uminta | `51627b4db943c3305efe7388379591e0e6f07b57` | `asveru-core/src` |
| Sestovi | Uminta | `8534a3a1febb7a6ee63db500b0bf31d9f4118156` | `sestovi-core/src` |
| Numoneta | Uminta | `1ec2aa7b7114bbcb66d3cd8c1271f75e2905a65b` | `native/src` |

Each candidate includes its own `STD-04-source-reconciliation.tsv`: every reference engineering source/test/build path across STD-02A–H, original reference preimage, isolated component blob, assembled blob, derived source path, exact derivative baseline blob and disposition. A path row is a stage/file pair; overlapping files may appear twice. NEW_PATH identifies new or missing helper paths, not permission to copy. EXACT_OTHER_REFERENCE_PREIMAGE identifies an exact match with the other reference, rather than forcing use of a technically different source merely because a coin has hybrid consensus. Divergence/alternate paths require semantic adaptation. No automatic copy of entire wallet, chain identity, RandomX or init implementations.

## Reconciliation summary

| Coin | Stage/file rows | Exact preferred preimage | Exact other reference | Divergent | New helper/path | Alternate path | No same path |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Denzuve | 27 | 7 | 0 | 11 | 8 | 0 | 1 |
| Duprezo | 27 | 6 | 0 | 11 | 8 | 1 | 1 |
| Asveru | 29 | 6 | 2 | 11 | 9 | 0 | 1 |
| Sestovi | 29 | 3 | 1 | 15 | 9 | 0 | 1 |
| Numoneta | 29 | 5 | 0 | 11 | 9 | 2 | 2 |

## Implemented now: qualified STD-02A P2P and IPC components

- All five derivative net.cpp and net.h have the shared, default-disabled isolated peer qualification slot predicate and corresponding native unit test added. Four resulting net.cpp/net.h pairs are identical to Aurzola. Sestovi retains its existing SESTOVI_LOCAL_QUALIFICATION_ONLY early return, suppressed network activation and nonblocking peer-readiness guard; the inserted slot calculation is after the early return. No new operator-facing flag or activation. Existing connection defaults and per-network parameters are unchanged.
- All five use the already reference-qualified identical mining.cpp compile-time equality guard between generated IPC MAX_MONEY and native consensus MAX_MONEY, including non-test builds. Four existing schema constants already match and are preserved unchanged. Asveru's stale IPC schema limit is corrected from 2,100,000,000,000,000 to 11,000,000,000,000,000 atomic units (21m to 110m at 10^8 atoms per coin); consensus amount.h is untouched. This is a concrete interface discrepancy, not demonstrated as a cause of Alpha live failures.

| Coin | Existing schema maxMoney (atoms) | Candidate schema | Native limit verified by fixture |
| --- | ---: | ---: | --- |
| Denzuve | 2100000000000000 | 2100000000000000 | Match |
| Duprezo | 5000000000000000 | 5000000000000000 | Match |
| Asveru | 2100000000000000 | 11000000000000000 | Match |
| Sestovi | 9223372036854775807 | 9223372036854775807 | Match |
| Numoneta | 55500000000000000 | 55500000000000000 | Match |

All five compiled the same standalone fixture against their actual consensus amount.h, the shared peer helper and existing pinned arithmetic header where needed. Seven peer assertions plus schema-vs-native constexpr check passed normally and with UBSan (10 total runs). The original Asveru schema value failed the constexpr check as expected; the corrected one passed. No Cap'n Proto generated header, real peer connections, daemon or native tests were executed by the local fixture.

Arithmetic provenance: Denzuve's cmake/XnuvaModulePins.cmake and Numoneta/Duprezo ProfundusModulePins.json pin Xnuva-Atomic-Amount-Arithmetic revision 9383bc0d15608cb4a787a8034db15928ae5be907 via FetchContent; fetched include/consensus/amount_arithmetic.h blob 47d69794d893248f013630e37ae4d9eb901b347a is byte-identical to the reference local header. Denzuve and Numoneta intentionally have no committed local copy. Duprezo also wires the pinned module to core_interface despite its local amount.h still using the legacy range expression. Use that existing module dependency instead of vendoring duplicate code. Asveru/Sestovi have the identical committed local header.

## Subsequent reconciliation instructions (blocked pending assembled native qualification)

| Stage | Shared implementation direction | Necessary adaptation/diversity |
| --- | --- | --- |
| 02B Historical readiness | Extract the existing mechanics into the shared readiness helper; keep wrappers and inputs. | Asveru's source exactly matches Aurzola's preimage; Denzuve/Sestovi differ. Duprezo/Numoneta identity header is under xnuva/; inspect actual callers, do not copy genesis or history. Retain all identity, stale-tip and production admission gates. |
| 02C RandomX | Share complete digest-cache semantics only after seed/hash parity and native wrong-seed/header-sync tests. | Denzuve and Asveru/Sestovi differing adapters need targeted merge; preserve portable/accelerated selection, wrappers and namespaces. Duprezo separate context and vendored RandomX; Numoneta xnuva/randomx.cpp + seed tracker. No seed, activation, work-target, hash algorithm, fork-choice or performance-mode default change. |
| 02D Shield | Reuse low-level envelope record-store interfaces only after schema, transactional, key and migration reconciliation. | Denzuve/Duprezo/Asveru/Sestovi CheckCustodyRecords vs reference and Numoneta ValidateRecord; native custody implementation and build linkage differ. Denzuve/Duprezo/Numoneta lack same cmake/profundus.cmake path; confirm native CMake/module linkage rather than copying. Do not replace ownership, encryption or activation permissions. |
| 02E DB persistence | Use identical Aurzola txdb preimage for Denzuve, Duprezo, Asveru and Sestovi (including the two hybrid coins). | Numoneta has immutable DB_HYBRID records, historical origin, parent consistency and sync_hybrid; adapt staging helpers without Uminta-specific issuance types/keys. Preserve synchronous writes and final checkpoint semantics. |
| 02F Stake lifecycle | Adapt the helper to each native hybrid producer, not Uminta's founding actor. | Asveru wallet/asveru_staking.cpp, Sestovi node/sestovi_stake_producer.cpp, Numoneta wallet/rpc/wallet.cpp stakeprotected. Preserve selected/locked wallet, admission, authentication, extra script-valid guard, reward/maturity and historical kernel rules. Pure PoW derivatives not applicable. |
| 02G Wallet | Reuse amount CheckedAdd and bounded output lookup at native call sites. | Four derivative receive.cpp preimages match reference; Sestovi has necessary generated-reward/coinstake fee differences. All wallet.cpp and protected records differ; adapt exact call sites. Preserve differing maturity, wallet loaders and policy cap. |
| 02H Startup/recovery | Apply same cancellation-preserving retry helper and checks at matching points. | All init.cpp files differ; preserve Sestovi production no-reindex rule/qualification gates, Numoneta profile interlocks, wallet load differences; avoid erasing any shutdown/producer guard. |

## Gates

1. Complete and correct both assembled reference native campaigns, including their outstanding historical/wallet/isolated tests.
2. Native-qualify the staged derivative STD-02A adaptation with each coin's actual build profile, including generated Cap'n Proto guard, peer_qualification_policy_tests and net_peer_connection_tests. The default-off helper is not evidence of peer connectivity.
3. Stage and native-qualify remaining derivative adaptations against their own coin-specific history, staking and monetary policy. Reconcile before/after historical chain tips, UTXOs, ownership, wallet balances and maturity, Shield status, producer credit, restart and interruption recovery.
4. Refer reconciled programme to Dot only at final review as requested. No production ignition or published Beta release without separate qualification/owner decision.

The branch is a candidate, not a production release and not evidence that any live defect has been repaired operationally.
