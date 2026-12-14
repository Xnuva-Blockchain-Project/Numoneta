# NUMT-P17 — Consolidated engineering checkpoint

## Verified evidence
- Historical genesis runtime 47138979989; archive admission gate 47141266825. Full actual archive replay remains pending.
- Shared native adapters 47141772848.
- Common configurable PoW 47144865517; native boundary 47145520771.
- Native common RandomX contexts 47147186946.
- Forward difficulty and issuance arithmetic 47148775504.
- HRR candidate accounting 47151500694 and 47151499735 (HRR repository).
- Native selective eligibility/HRR candidate 47152074301.
- Quantum laboratory 47153197073.

P17 reuses the already qualified checked-add arithmetic in native input sums, transaction output sums and historical reconciliation totals. Historical MAX_MONEY, reject reasons, transaction encoding and digest rules are unchanged. One delta compile/link and genesis runtime check qualifies the combined replay candidate after these changes; no actual historical archive is required in CI and no repeat full module suite.

## Outstanding engineering, not merely tests
1. Forward consensus: fixed activation 175169; agree and implement actual initial RandomX target, spacing, ASERT half-life, seed schedule and ordinary emission. Wire contextual validation, unindexed header sync, mining templates and block acceptance consistently. Preserve the historical tip and ledger; donor chainwork assumptions must not be carried across unchecked.
2. Native issuance and selective eligibility: persistent branch-local accounting with deterministic undo/reorg/restart, height-aware amount bounds, public/dev payout validation, agreed rounding and recipient rules. Shared PoS engine is still a foundation; no qualified hybrid consensus.
3. HRR: authenticate evidence and ownership, reconcile overlapping rights across both categories, deterministic claim and oversubscription rules, durable registry and undo. No issuance before these are implemented.
4. Quantum Shield: standalone module remains research-only; pinned Aurzola laboratory implementation is qualified in Numoneta's domain but not production protected-output semantics, wallet migration or mainnet activation.
5. Native identity: donor test-network settings, RPC defaults, wallet/data-directory identity and GUI localisation still need explicit Numoneta review. No operational daemon, wallet, CLI, miner or public release yet.
6. T620: independently audit the recovered archive completeness and exact digest, full native replay and historical UTXO reconciliation, comprehensive native regression, real-network block and wallet acceptance, backup/restore, treasury where applicable, restart/recovery, 24–48 hour sustained operation, explicit operator launch approval. Do not interrupt the current Aurzola campaign.

The green evidence is scoped to each candidate and is not a production readiness percentage. The current executable remains a historical-only offline replay candidate. Neither this checkpoint nor a green CI run authorises mainnet activation. The production gate is T620 plus explicit operator approval.
