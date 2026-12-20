#!/usr/bin/env python3
"""Read-only Beta Rocket source reconciliation. Requires Python 3 and Git."""
import argparse
import csv
import subprocess
import sys

def git_tree(repo, ref, root):
    # Resolve to a commit first: no option injection through ref or path.
    commit = subprocess.check_output(
        ["git", "-C", repo, "rev-parse", "--verify", "--end-of-options", ref + "^{commit}"],
        text=True).strip()
    prefix = root.strip("/") + "/" if root.strip("/") else ""
    raw = subprocess.check_output(["git", "-C", repo, "ls-tree", "-r", "-z", commit, "--", prefix])
    entries = {}
    for record in raw.split(b"\0"):
        if not record:
            continue
        meta, path = record.split(b"\t", 1)
        mode, kind, sha = meta.decode("ascii").split()
        path = path.decode("utf-8", "surrogateescape")
        if kind == "blob" and path.startswith(prefix):
            entries[path[len(prefix):]] = (mode, sha)
    if not entries:
        raise ValueError("No tracked blobs under source root: " + root)
    return entries

def classification(path):
    p = path.lower()
    if any(x in p for x in ("test/", "bench/", "fuzz/", "test_", "_test.")):
        return "TEST_REVIEW"
    if any(x in p for x in ("chainparams", "chain_identity", "genesis", "historical", "recovery",
                            "restitution", "monetary", "subsidy", "emission", "issuance",
                            "stake", "hybrid", "consensus/", "pow.", "pow/", "validation",
                            "primitives/", "script/", "serialize", "protocol", "headers_wire",
                            "coins.", "txdb.")):
        return "CONSENSUS_OR_HISTORY_REVIEW"
    if any(x in p for x in ("profundus", "shield", "wallet/", "walletdb", "crypto/", "randomx")):
        return "SECURITY_OR_WALLET_REVIEW"
    if p.startswith("qt/") or "locale" in p:
        return "GUI_OR_BRANDING_REVIEW"
    if any(x in p for x in ("cmake", "makefile", "build", "configure")):
        return "BUILD_REVIEW"
    if any(x in p for x in ("net", "miner", "mining", "init", "rpc/", "node/")):
        return "INFRASTRUCTURE_REVIEW"
    return "OTHER_REVIEW"

def compare(coin, reference):
    for path in sorted(set(coin) | set(reference)):
        a, b = coin.get(path), reference.get(path)
        if a == b:
            continue
        status = "COIN_ONLY" if b is None else "REFERENCE_ONLY" if a is None else "DIFFERENT"
        yield (path, status, classification(path), a[0] if a else "",
               a[1] if a else "", b[0] if b else "", b[1] if b else "")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--coin-repo", required=True)
    p.add_argument("--coin-ref", required=True)
    p.add_argument("--coin-root", required=True)
    p.add_argument("--reference-repo", required=True)
    p.add_argument("--reference-ref", required=True)
    p.add_argument("--reference-root", required=True)
    args = p.parse_args()
    try:
        a = git_tree(args.coin_repo, args.coin_ref, args.coin_root)
        b = git_tree(args.reference_repo, args.reference_ref, args.reference_root)
        writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
        writer.writerow(("path", "status", "review_queue", "coin_mode", "coin_blob",
                         "reference_mode", "reference_blob"))
        writer.writerows(compare(a, b))
        common = set(a) & set(b)
        same = sum(a[k] == b[k] for k in common)
        print(f"common={len(common)} identical={same} changed={len(common)-same} "
              f"coin_only={len(set(a)-set(b))} reference_only={len(set(b)-set(a))}",
              file=sys.stderr)
    except (ValueError, subprocess.CalledProcessError, OSError) as exc:
        print(f"Audit failed: {exc}", file=sys.stderr)
        return 2
    return 0

if __name__ == "__main__":
    sys.exit(main())
