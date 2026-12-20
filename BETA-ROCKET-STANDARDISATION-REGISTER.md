# EuropaZeus — Beta Rocket Standardisation Register
Adopted for engineering implementation: 2026-12-20. Companion to BETA-ROCKET-PROGRAMME-AND-RECONCILIATION.md.

## Mandate
Standardise by default; retain diversity only where justified by historical validity, monetary policy, consensus, network identity, wallet compatibility or security. Preserve seven independent chains. Aurzola is the PoW reference; Uminta the hybrid reference. Numoneta requires both comparisons because its forward production source admits authenticated stake proofs. Reference implementation is not automatically correct. No bulk overwrite, rebasing, history rewriting, activation change, main/Alpha tag edits or unqualified mainnet release.

## Frozen reconciliation inputs
These are the source commits inspected, not release approvals.

| Rocket | Source root | Baseline commit |
|---|---|---|
| Aurzola | `aurzola-core/src/` | `4ac8e2571883e396a3f9d7e96fb5dbdbb5bb0692` |
| Uminta | `core/src/` | `835f43350808d6789630a556e31297e7528ea57a` |
| Denzuve | `denzuve-core/src/` | `6938c09dac6fb2c578c77671742aafe3f494863a` |
| Numoneta | `native/src/` | `e5d8da4f8fb9c240125b0c4c4814f90ca9f21499` |
| Duprezo | `src/` | `5771436ceabe089294674c7616c4d8e6a4bcbeb8` |
| Asveru | `asveru-core/src/` | `35cda8b4a682ee3fb664c2efca999e184f9492a8` |
| Sestovi | `sestovi-core/src/` | `6e25fe089db6a9d8c32dd37ac62f5a7026abe3b5` |

| Rocket | Reference | Identical | Different | Coin only | Reference only |
|---|---|---:|---:|---:|---:|
| Aurzola | Uminta | 1856 | 183 | 13 | 36 |
| Uminta | Aurzola | 1856 | 183 | 36 | 13 |
| Denzuve | Aurzola | 1812 | 213 | 14 | 27 |
| Numoneta | Aurzola | 1663 | 319 | 236 | 70 |
| Duprezo | Aurzola | 1689 | 321 | 194 | 42 |
| Asveru | Uminta | 1833 | 209 | 56 | 33 |
| Sestovi | Uminta | 1826 | 214 | 57 | 35 |
| Numoneta | Uminta | 1649 | 333 | 236 | 93 |

The TSVs under beta-standardisation/ enumerate EVERY nonmatching tracked blob in the selected source roots with path, mode, blob hashes and provisional review queue. Archived source outside those roots and dependencies outside them are not included. A queue is not a semantic verdict. No hash or path mismatch alone proves a defect. Resolve all entries as D1 (history/consensus), D2 (parameter), D3 (necessary architecture), D4 (unnecessary implementation), or D5 (reproduced defect); record rationale, owner, test and disposition before modifying executable code. Files may contain mixed classifications; split by function where needed.

## Preserve versus standardise
| Rocket | Mandatory distinctiveness | Standardisation candidate |
|---|---|---|
| Aurzola | Europa history, recovery/repayment, 15,000 Shield / 19,000 RandomX boundaries, monetary policy | Shared runtime, readiness, P2P and wallet; remove coin-specific recovery from shared engine |
| Denzuve | TAO history, transition 2,566, first RandomX target, 50 initial subsidy | Common contextual hashing, readiness, Shield, RPC and wallet adapters |
| Duprezo | XNUVA history, ASERT 12h half-life, 120s target, genesis proof exception, Shield 9,000 | Common RandomX runtime with existing seed schedule, readiness, wallet and build |
| Numoneta | AMLToken history, revival 175,169, restitution, six-phase emission, hybrid eligibility and proof accounting | Compare PoW runtime with Aurzola, PoS and persistence lifecycle with Uminta; preserve format and existing admission semantics |
| Uminta | Founding genesis, issuance and adaptive hybrid rules, 61.8/38.2 allocation and fees | Shared runtime, ledger interfaces, protected wallet and recovery |
| Asveru | Hopium history, 180,000 activation, eligibility, legacy rewards, issuance cap, PoW endpoint | Common staking lifecycle, shared readiness, networking and custody |
| Sestovi | Zeus history, 32,000 activation, historical reward/fee, PoW endpoint and wire format | Common staking lifecycle, readiness, networking, database-only custody separation |

## Evidence-based work packages
| ID | Scope | Evidence | Acceptance |
|---|---|---|---|
| STD-RX | Canonical RandomX resource/runtime API | Aurzola and Uminta crypto/pow/randomx.cpp and .h have equal blobs; Denzuve and Asveru/Sestovi lack reference digest memoisation; Duprezo and Numoneta have alternate context wrappers | Equal old/new per-chain proof vectors, seed epochs/reorg handling, allocation failure is local, bounded memory, cancellation, benchmark |
| STD-READY | Mining and staking readiness | Distinct preflight paths in node/miner.cpp; Uminta founding stale-tip recovery vs Aurzola recovery vs Denzuve canonical guard; Sestovi opts in separately | Identical safety outcomes for canonical, wrong-chain, IBD, stale, no-peer and restart cases; explicit, preserved policy overrides |
| STD-P2P | Transport and peer qualification | net.cpp equal across five coins; Uminta manual qualification slot logic; Sestovi qualification network suppression | Preserve production admission and isolation; network magic/wire/header vectors; sustained sync and reconnect |
| STD-DB | Atomic ledger persistence | txdb.cpp equal across five; Uminta & Numoneta immutable block-keyed records and sync-before-publish patterns | Preserve serialized formats, atomic commit and recovery; historical replay and crash/restart fixtures |
| STD-SHIELD | Shield wallet implementation | Seven distinct wallet/profundus_records.cpp; Sestovi separates standalone DB record functions from node runtime | Preserve protected output/authorization encodings, key custody and migration; positive/negative spending vectors; independent security review |
| STD-POS | Shared producer lifecycle | Uminta founding producer; Asveru wallet staking; Sestovi signed-candidate producer; Numoneta hybrid admission | Preserve chain-specific timestamp, targets, maturity, signature, reward, fork choice; live proof acceptance |
| STD-BUILD | Build integration | Different module wiring and native source roots | Reproducible pinned dependencies, native compilation and test evidence across supported platforms |
| STD-GUI | Shared wallet presentation | Asveru/Sestovi walletmodel.cpp normalize to Uminta after branding/comment/whitespace normalization | Preserve coin-specific capability/branding, wallet actions and semantics; GUI smoke tests |

## Sequence and gates
1. Beta-STD-01: inventories generated and review queues established (this commit); function-level approval remains open.
2. Beta-STD-02: consolidate non-consensus infrastructure in the reference rockets first, one bounded change set at a time. Test normal and qualification paths.
3. Beta-STD-03: reconcile proof and consensus interfaces, preserving historical semantics. Differential replay and boundary tests are mandatory.
4. Beta-STD-04: reproduce Alpha failures, correct root causes, add regression tests; no bypasses of protections.
5. Beta-STD-05: independently review and qualify Aurzola and Uminta; owner-authorised mainnet launch only after Golden Standard evidence and Quantum Shield gate. Observe, repair, relaunch.
6. Beta-STD-06: propagate approved fixes to each derivative with its own policy and regression tests, not whole-tree copying.
7. Beta-STD-07: independent live network acceptance, accounting, treasury, restart/recovery and 24–48h sustained operation per rocket.

Non-consensus changes must still prove production behaviour and historical compatibility. New consensus behaviour requires explicit forward-only activation and separate owner approval; no such change is authorised by this register. Dot independent GO/NO-GO controls release. Evidence, source SHA, test results and remaining limitations must be recorded for each stage. No Alpha or main edits.

## Reproduce the inventory
Run the read-only standard-library tool against local Git clones (no network needed after cloning):
```sh
python3 beta-standardisation/reconcile.py \
  --coin-repo /path/to/Denzuve --coin-ref 6938c09dac6fb2c578c77671742aafe3f494863a --coin-root denzuve-core/src \
  --reference-repo /path/to/Aurzola --reference-ref 4ac8e2571883e396a3f9d7e96fb5dbdbb5bb0692 --reference-root aurzola-core/src
```
Tool verifies refs and fails on missing source roots; outputs only differing tracked blobs with review queues; stderr summary counts. Tested on temporary local fixture repositories covering identical, changed, coin-only and reference-only files. No consensus/runtime code changed by this baseline commit.

## Status
The inventory is a complete file-level difference list within the declared roots, not a completed function-level audit; all semantic dispositions and production qualification remain open. Do not infer that live bugs are repaired from this commit.
