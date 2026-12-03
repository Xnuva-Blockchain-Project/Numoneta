# Duprezo Profundus — DPZE-P01 foundation and release boundary

2026-12-03. Development only; production qualification remains OPEN.

## Immutable starting references
- Full transition source: `10ec804f4be0c0925e1c6c36d33b463c1539c105` on modernisation/duprezo-transition-release-1.
- Original transition baseline: `a055ca1d9d128aaa6809e470514a181354b6c848`. Comparison: 34 ahead, zero behind, 28 changed paths; inspect final delta independently.
- Main is a separate history; do not rebase or merge it into the source branch.
- Denzuve reference: https://github.com/Xnuva-Blockchain-Project/Denzuve/commit/13e23ecdb14da59d9ec204a69c5561d7a551e941
- Localisation correction from Aurzola/Denzuve: e78d15a0db30585363ff8e4363e07c20d72c1c45; use Python -B and preserve clean worktrees. Confirm compatibility before importing.
- Prior Duprezo handover: [DPZE-007-GITHUB-HANDOVER.md](DPZE-007-GITHUB-HANDOVER.md). Retain all outstanding gates.

## Network and accounting contract
Preserve genesis 0000410149e74469ea857100515f786d4bff7fdaf05863ca1b0948cf8f049f9f, block 1 c1430034fe105fae719ae896847b26a95b3e896973502ff1cdc5efaac93988a2, launch tag and history; legacy P2P 29444, RPC 29544, message magic e3fca792, address prefixes, Bech32 HRP xnuva, existing wallet and datadir compatibility. Preserve RandomX v2 contextual proof, SHA256d block identity, ASERT, 120s spacing, 43200s ASERT half-life, zero genesis subsidy, 25 initial subsidy, 1000000 reward-bearing-block halving interval, 100-block coinbase maturity, 8 decimal precision, MAX_MONEY 50000000 coins, no premine or tail emission. Verify all parameters against native code and replay evidence; documentation alone is not proof. Rename presentation separately from consensus identifiers.

## Batched execution
1. P01: immutable baseline, source audit, existing evidence-tool unit tests, no change to production code.
2. P02: inventory exact Denzuve/Aurzola shared dependencies; pin and verify independent module repos, not copied coin-specific consensus. Preserve native RandomX v2 and ASERT; compare full/light modes, branch seed rollover, failure and restart handling before adoption.
3. P03: native adapter integration, resilience, wallet/accounting, mining GUI and RPC, compatibility and localisation including the corrected pin. Preserve legacy addresses/config/datadir; do not change deployment scripts without a separately reviewed migration plan.
4. P04: Quantum Shield native integration with explicit version/activation rules, fail-closed validation, protected transaction and wallet recovery tests, legacy key/transaction compatibility. No unqualified mainnet activation or claims of quantum resistance for unprotected outputs.
5. P05: deep identity/branding, source ownership and attribution, binary packaging, focused compile and functional CI. Reuse prior module evidence only for identical pins/configuration; test Duprezo-specific integration independently.
6. P06: freeze exact source and dependency commits; publish a consolidated T620 runner and evidence manifest. Isolated clean builds and complete applicable regression suite, fixed-tip replay, normalized wallet and treasury reconciliation, real-network acceptance, coinbase maturity and wallet credit, explorer, restart/recovery and 24–48h sustained operation. Do not interfere with Aurzola or Denzuve qualification. Explicit release approval required.

## Current state
P01 preparation only. No native code change, release, mainnet activation, or runtime PASS claimed. GitHub qualification is not a substitute for independent real-network evidence. Never publish private wallet evidence.
