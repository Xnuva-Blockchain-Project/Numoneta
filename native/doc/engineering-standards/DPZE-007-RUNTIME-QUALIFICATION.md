# DPZE-007 — Runtime qualification programme
Status: all runtime gates OPEN. No production deployment authorized.

## D3 — Historical reconciliation
Use independently restored, isolated copies of the same immutable original chain snapshot. Record original binary and candidate binary hashes, snapshot manifest, exact source revisions and startup arguments. Disable networking and assumevalid during independent replay; do not reuse candidate chainstate from the original. Require full block validation logs. Export complete getblockheader verbose records in ascending height as blocks, getblockchaininfo as blockchain and gettxoutsetinfo hash_serialized_3 (without index) as utxo. Ensure tip remains fixed before and after export. Compare using contrib/duprezo/reconcile_chain.py. MATCH only establishes evidence equivalence; independent replay provenance must also pass. Never upload private wallet or credential evidence to GitHub.

## D4 — Wallet migration and accounting
Use verified backups, not original live wallets. Record wallet format and encryption state, original tip, receive addresses and ownership, confirmed/immature/untrusted balances, transaction IDs and categories, unspent outpoints, atomic amounts, spendability, watch-only and locked outputs. Compare at identical fixed tip and equivalent wallet state. Verify historical transaction discovery, rescan, encrypted unlock and signing on isolated copies, backup/restore and change ownership. Never export private keys or passphrases to logs. No automatic migration or overwrite of original wallet. A balance match alone is insufficient.

## D5 — Mining and block acceptance
Qualify regtest first: valid and invalid proofs, genesis exception, seed epoch boundaries, nonce exhaustion, mining/validation digest equality, subsidy boundaries, coinbase maturity 100 on mainnet and configured test parameters independently checked. Require separate receiving node validation and wallet credit. Test restart during mining. Mainnet live acceptance only under separately authorized controlled test; do not alter consensus or force new activation. Shared engine candidate currently test-only; historical replay of inherited path cannot qualify a future shared production path.

## D6 — Treasury and explorer
Use isolated service configurations or read-only observations first. Reconcile accepted block hash, coinbase outpoint, recipient, maturity, atomic amount and accounting entry. Check duplicate ingestion, orphan/reorg reversal, restart/idempotency, RPC failure and recovery. Verify explorer height, block and transaction identity against independent node. Do not redirect live rewards, change service timers, or publish wallet addresses unnecessarily.

## D7 — Recovery
Test controlled stop/start, wallet backup restore, interrupted sync, reindex and isolated recovery from verified block archives. Reconcile chain and wallet at same tip. Preserve originals, document rollback and compatibility limits, do not downgrade mutated wallet databases without verified restoration.

## D8 — Sustained operation
Require 24–48 hours of observed continuous candidate operation, logs of height, peer count, RPC responsiveness, memory/disk/CPU, accepted blocks, wallet credit and treasury/explorer health. Classify every interruption, reorg and resource failure. Restart the observation period after material corrections. No unattended deployment or simulated PASS.

## D9 — Release
Review source provenance, dependency pins, complete test register including skipped tests, native GUI and localisation, approved artwork, packaging, historical replay, wallet accounting, real-network block acceptance, recovery and sustained operation. Record exact candidate revision and binary hashes. Explicit release approval required. No gate is satisfied by preparing scripts or documents.
