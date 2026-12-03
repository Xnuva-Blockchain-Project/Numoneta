#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# One consolidated offline replay using the already qualified native importer.
set -euo pipefail
umask 077
usage() { echo "Usage: bash $0 --preflight|--replay /absolute/path/to/recovered/blk00000.dat" >&2; exit 2; }
[[ $# == 2 ]] || usage
mode="$1"
source="$2"
[[ "$mode" == --preflight || "$mode" == --replay ]] || usage
[[ "$(id -u)" != 0 ]] || { echo "Run as the ordinary qualification user, not root." >&2; exit 1; }
[[ "$source" == /* && -f "$source" && ! -L "$source" && -r "$source" ]] || { echo "Use an absolute path to the recovered regular file, not a symlink." >&2; exit 1; }
root="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
cd "$root"
[[ -z "$(git status --porcelain --untracked-files=all)" ]] || { echo "Use a clean dedicated source checkout." >&2; exit 1; }
revision="$(git rev-parse HEAD)"
# Reject unrelated checkouts and require both already qualified batches in ancestry.
git merge-base --is-ancestor 2928ebcd8b4c957bb08c88c14d3a10cecca819fd "$revision"
git merge-base --is-ancestor d5bf25166f3ad57e2cb1f8240dc7494445c7b0ce "$revision"
size="$(stat -c %s -- "$source")"
(( size > 0 && size <= 4294967296 )) || { echo "Archive exceeds the current admission guard or is empty." >&2; exit 1; }
work="$(mktemp -d "$HOME/numoneta-replay-XXXXXXXX")"
echo "Evidence directory: $work"
printf '%s\n' "$revision" > "$work/source-commit.txt"
sha256sum -- "$source" | tee "$work/archive-before.sha256"
# Existing independent audit; no new implementation of header consensus.
python3 -B "$root/profundus/network_reference/audit_blockfile.py" "$source" | tee "$work/archive-audit.log"
sha256sum -c "$work/archive-before.sha256"
if [[ "$mode" == --preflight ]]; then
    echo "PASS: read-only archive preflight. No native build or replay performed."
    exit 0
fi
for cmd in cmake ninja sudo unshare runuser; do command -v "$cmd" >/dev/null; done
# Candidate creates /tmp scratch; keep conservative free-space margin there.
available="$(df -PB1 /tmp | awk 'NR==2 {print $4}')"
(( available >= size * 3 + 1073741824 )) || { echo "Insufficient /tmp free space for copy, blocks and chainstate." >&2; exit 1; }
# Source tree remains untouched. Build the combined P07+P08 candidate once.
cmake -S "$root/native" -B "$work/build" -G Ninja \
    -DNUMONETA_COMPILE_ONLY=ON -DNUMONETA_REPLAY_LINK_ONLY=ON \
    -DNUMONETA_REPLAY_SMOKE=ON -DNUMONETA_REPLAY_ARCHIVE=ON \
    -DCMAKE_BUILD_TYPE=Release -DENABLE_WALLET=OFF \
    -DWITH_EMBEDDED_ASMAP=OFF -DWITH_CCACHE=OFF \
    2>&1 | tee "$work/configure.log"
for flag in ENABLE_WALLET BUILD_DAEMON BUILD_GUI BUILD_CLI BUILD_BITCOIN_BIN BUILD_TESTS BUILD_UTIL_CHAINSTATE BUILD_KERNEL_LIB BUILD_WALLET_TOOL; do
    grep -Ex "$flag:(BOOL|INTERNAL)=OFF" "$work/build/CMakeCache.txt"
done
cmake --build "$work/build" --target numoneta_replay_candidate -j2 2>&1 | tee "$work/build.log"
test -z "$(git status --porcelain --untracked-files=all)"
sha256sum "$work/build/bin/numoneta_replay_candidate" > "$work/binary.sha256"
sha256sum -c "$work/archive-before.sha256"
# Preserve logs and report exit status even on failure. Do not start a service.
set +e
sudo unshare --net -- runuser -u "$(id -un)" -- \
    "$work/build/bin/numoneta_replay_candidate" --replay-archive "$source" \
    2>&1 | tee "$work/historical-replay.log"
status=( "${PIPESTATUS[@]}" )
set -e
printf 'native=%s tee=%s\n' "${status[0]}" "${status[1]}" > "$work/replay-exit.txt"
sha256sum -c "$work/archive-before.sha256" | tee "$work/archive-after-check.log"
sha256sum "$work/"*.log "$work/source-commit.txt" "$work/binary.sha256" "$work/replay-exit.txt" > "$work/SHA256SUMS"
[[ "${status[0]}" == 0 && "${status[1]}" == 0 ]]
grep -F 'NUMT_REPLAY_RESULT=PASS' "$work/historical-replay.log"
grep -F 'NUMT_REPLAY height=175168' "$work/historical-replay.log"
echo "PASS: exact historical replay and ledger reconciliation. Evidence: $work"
