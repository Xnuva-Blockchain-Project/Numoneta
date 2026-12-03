# NUMT-P07 — Consolidated historical archive replay

P05K genesis-only runtime passed Actions 47138979989. P06 consolidated native delta passed Actions 47140157079. Reuse both existing contracts and the native block-file importer. Do not repeat shared module campaigns.

This batch adds explicit NUMONETA_REPLAY_ARCHIVE, off by default, requiring the existing wallet-free isolated smoke and link modes. It accepts only --smoke-genesis or --replay-archive FILE. All existing fixed network, RPC, wallet, scratch directory and stop-after-import controls remain. The input must be a regular non-symlink file, copied read-only into private scratch and authenticated against the historical archive SHA256 77b005775f3d87429571a52b491aeadd0787b3350b3b96249fb1a169964cbf03 before native import. The copy is limited to 4 GiB and made read-only. No arbitrary configuration or data directory is accepted. The existing full historical UTXO report checks exact tip, genesis, chainwork, amounts, transaction/output counts and legacy hash_serialized_2. No normal executable is installed.

CI performs one build and checks the existing genesis startup plus negative archive admission cases (bad contents, symlink and nonregular source, network and arbitrary argument denial). No private archive is uploaded to GitHub. A positive full archive replay is necessarily a separate operator execution on a machine with the authenticated historical data. CI cannot qualify the full ledger without it.

## Operator procedure after CI passes

On an isolated Linux qualification host with the exact recovered historical block file (not a live node's active file), clone the development branch into a separate workspace. Obtain the source file from the verified read-only archive; do not use any wallet or chainstate. Run:

```sh
set -euo pipefail
SOURCE=/absolute/path/to/recovered/blk00000.dat
python3 profundus/network_reference/audit_blockfile.py "$SOURCE"
cmake -S native -B replay-build -G Ninja \
  -DNUMONETA_COMPILE_ONLY=ON -DNUMONETA_REPLAY_LINK_ONLY=ON \
  -DNUMONETA_REPLAY_SMOKE=ON -DNUMONETA_REPLAY_ARCHIVE=ON \
  -DCMAKE_BUILD_TYPE=Release -DENABLE_WALLET=OFF \
  -DWITH_EMBEDDED_ASMAP=OFF -DWITH_CCACHE=OFF
cmake --build replay-build --target numoneta_replay_candidate -j2
sudo unshare --net -- runuser -u "$(id -un)" -- \
  "$PWD/replay-build/bin/numoneta_replay_candidate" --replay-archive "$SOURCE" \
  2>&1 | tee historical-replay.log
grep -F 'NUMT_REPLAY_RESULT=PASS' historical-replay.log
sha256sum historical-replay.log
```

If the independent auditor rejects physical ordering, padding, digest or headers, stop and investigate; do not relax the reference or silently change the adopted tip. An original physical archive may not be a contiguous canonical stream. If the import fails or evidence differs, preserve the scratch data and log for diagnosis. There is no mainnet activation, balance issuance, restitution processing, or staking activation in this batch. The 4 GiB admission limit is an engineering guard, not a consensus rule; verify actual archive size before execution.
