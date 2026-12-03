# NUMT-P09 — Consolidated operator replay handover

## Qualified prerequisites
- P07 archive admission and runtime regression: Actions 47141266825, commit 2928ebcd8b4c957bb08c88c14d3a10cecca819fd — success.
- P08 shared native adapters: Actions 47141772848, commit d5bf25166f3ad57e2cb1f8240dc7494445c7b0ce — success.
- The full archive has not been imported into the modern native client. P07 and P08 are separately qualified; the combined executable must still be built and exercised with the actual recovered file.

## One operator batch
Use the existing recovered file on the development machine, not a live node data directory. The new script uses the existing canonical file audit, the existing native build and the existing exact reconciliation report. It creates a dedicated evidence and build directory outside the source checkout and uses the native candidate's private scratch directory. It never installs a binary or starts a service.

```bash
SOURCE="$HOME/AML-Recovery/originals/Amlbitcoin-flash-20260914_154810/blocks/blk00000.dat"
bash profundus/run_historical_replay.sh --preflight "$SOURCE"
# Run only after preflight passes, and when a suitable qualification host is available:
bash profundus/run_historical_replay.sh --replay "$SOURCE"
```

Preflight is read-only and needs no native build. It verifies the exact file checksum and ordered header chain. An original block file may contain padding or out-of-order records; stop on rejection rather than alter the reference or adopt a different chain. The script is newly prepared, not yet operator-executed. Full replay also checks exact UTXO identity and records binary/source/archive digests and logs. Do not treat the genesis-only smoke result as full historical acceptance.

## Next development priorities
Reuse the compatible shared components and their evidence; avoid forcing the Scrypt-based transition adapter or its different seed schedule into the historical SHA256d chain. The forward RandomX activation, issuance schedule, development recipient policy, staking allocation and restitution claim verification require separate consensus design, implementation and qualification. The pinned PoS repository and historical restitution foundation do not yet provide a production hybrid or issuance engine. Quantum Shield reference remains distinct from activated transaction authorization. No historical wallet or live service changes are authorised.
