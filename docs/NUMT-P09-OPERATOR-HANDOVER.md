# Numoneta Profundus — T620 historical replay handover

## Scope and verified revision

The historical replay qualification is independent of revival activation. Use the exact successful consolidated native consensus revision `4d0c89cb680a3bdd0dcad690bcd335e523c08acb` (Actions 47170935898) until a newer exact revision has completed its required combined native checks. Batch 2 at `14d6074d01c84e823e3abdb656555f18141ef236` has passed wallet compilation in Actions 47174277395; its native job was still running when this handover was prepared. Do not assume overall success. This is preparation only: do not interrupt the existing Aurzola T620 campaign or change any services.

## One operator batch, when T620 is allocated

Use a fresh, dedicated checkout and a read-only copy of the original recovered block archive. The source is on the development machine at `~/AML-Recovery/originals/Amlbitcoin-flash-20260914_154810/blocks/blk00000.dat`. Its actual transfer to the T620 and completeness are not yet verified. Keep the original and the archival Contabo service untouched. Do not use a live data directory. Stage the file on the T620 by the operator's approved private transfer method; verify its SHA-256 is `77b005775f3d87429571a52b491aeadd0787b3350b3b96249fb1a169964cbf03`.

```bash
# On T620, only after the operator assigns the host to Numoneta.
# Choose a new empty checkout directory.
git clone https://github.com/Xnuva-Blockchain-Project/Numoneta.git "$HOME/numoneta-profundus-replay"
cd "$HOME/numoneta-profundus-replay"
git checkout --detach 4d0c89cb680a3bdd0dcad690bcd335e523c08acb
# Set SOURCE to the absolute path of the staged read-only archive.
read -r -p "Absolute path of staged historical block archive: " SOURCE
bash profundus/run_historical_replay.sh --replay "$SOURCE"
```

The existing runner performs the strict read-only preflight automatically before compilation. No second preflight is required. It checks the exact file digest, record framing, continuity, difficulty, proof and chainwork, then builds the isolated native importer and replays in a disconnected namespace. It never installs a binary or starts a service. An original block file may contain padding or out-of-order records; stop on rejection rather than weaken the digest or adopt different history. If the archive fails, recover an ordered canonical archive from the archival node via read-only RPC and independently verify and approve its new digest before changing the admission rule.

## Required historical acceptance evidence

- Height 175168, genesis `00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538`, tip `000000008be329b7f5186e61c86367ece62db781374cc7c4fee46ba296b40025`.
- Chainwork `00000000000000000000000000000000000000000000000000048f2b9dfa1d51`.
- 177886 UTXO-bearing transactions, 177933 unspent outputs, 14500000017516700 atomic units.
- Legacy UTXO digest `934e967cf542f38b0f4dfbd0b939d3b9789b288027efed0303adef187d91674a`.
- Native replay PASS, original archive checksum unchanged, source/binary/log evidence preserved.

A genesis smoke test is not historical replay. A successful historical replay is not production acceptance.

## Wallet migration

The existing native wallet library already includes `wallet::BerkeleyRODatabase` in native/src/wallet/migrate.cpp, used for descriptor migration. Reuse it; no new database parser. Its file-format version and flushed-LSN requirements may prevent direct import of an old wallet. Qualify only on an isolated disposable copy after checking the original digest and preserving independent backups; if the reader reports unflushed LSNs, use the historically compatible client on a separate copy, never change the original. Compare owned scripts, watch-only versus spendable ownership, balances, signing and restart/restore after historical rescan. No wallet files, private keys, passphrases or record dumps in GitHub or public logs. Compilation alone does not demonstrate migration compatibility.

## Remaining production gates

The approved caps and 5% share are not approval of the initial subsidy, halving interval, recipient or exact rounding. They remain unset; no guessed values or placeholder address may be activated. Complete forward amount-range enforcement, actual issuance reporting, wallet qualification and operational integration before launch. HRR claim evidence, persistent eligibility, shared hybrid consensus and production Quantum Shield remain incomplete, and must not be represented as active. Full operational qualification and explicit release approval remain separate from this historical replay. No release or production activation based on this handover alone.
