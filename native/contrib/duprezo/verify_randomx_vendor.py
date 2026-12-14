#!/usr/bin/env python3
"""Offline Git-object comparison for DPZE-004; no build or node access.

Usage: python3 contrib/duprezo/verify_randomx_vendor.py DUPREZO_REPO XNUVA_REPO RANDOMX_REPO
Repositories must already contain the pinned commits. No fetch is performed.
"""
import argparse
import subprocess
import sys

BASE = "a055ca1d9d128aaa6809e470514a181354b6c848"
PIN = "853a3171ece198f60b5125a16dca83d68a8f53c3"
UPSTREAM = "aaafe71322df6602c21a5c72937ac284724ae561"


def inventory(repo, commit, prefix=""):
    tree = commit + (":" + prefix if prefix else "")
    raw = subprocess.check_output(
        ["git", "-C", repo, "ls-tree", "-r", "-z", tree]
    )
    result = {}
    for record in raw.split(b"\0"):
        if not record:
            continue
        metadata, path = record.split(b"\t", 1)
        mode, kind, oid = metadata.split()
        result[path] = (mode, kind, oid)
    if not result:
        raise ValueError("Empty tree: " + tree)
    return result


# Reviewed upstream-only export omissions, fixed to the exact pinned blobs.
# No source, build, license or arbitrary documentation difference is allowed.
EXPORT_OMISSIONS = {
    b".gitattributes": b"2b93d4173d0b2ecda4240fc1eb7ba0cdfb8800cb",
    b".gitignore": b"ec94c2c699a9fe45c3cd06edbda03ead6843cd45",
    b"audits/Report-Kudelski.pdf": b"3b56e40e29f5c3e6dafa124c082b2bdcf169d0c3",
    b"audits/Report-Quarkslab.pdf": b"d1e2dd7d5e4b1a5aceff7e380092b93e9f8d8f0f",
    b"audits/Report-TrailOfBits.pdf": b"bc282e5c4ccd1bb207a16630d75dff8b9f18895a",
    b"audits/Report-X41.pdf": b"cefb09ad0e3937d3b6c4e97e54a36167134e9daa",
}


def normalize_upstream(upstream, left, right):
    normalized = dict(upstream)
    for path, oid in EXPORT_OMISSIONS.items():
        if upstream.get(path) != (b"100644", b"blob", oid):
            raise ValueError("Unexpected upstream export entry: " + repr(path))
        if path in left or path in right:
            raise ValueError("Unexpected vendor export entry: " + repr(path))
        del normalized[path]
        print("Reviewed upstream-only omission:", repr(path), oid.decode())
    return normalized


def compare(label, left, right):
    differences = sorted(
        path for path in left.keys() | right.keys()
        if left.get(path) != right.get(path)
    )
    print(f"{label}: {len(left)} vs {len(right)} entries; "
          f"{len(differences)} differences")
    for path in differences:
        print(repr(path), left.get(path), right.get(path))
    return not differences


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("duprezo")
    parser.add_argument("xnuva")
    parser.add_argument("randomx")
    args = parser.parse_args()
    try:
        duprezo = inventory(args.duprezo, BASE, "src/randomx")
        xnuva = inventory(args.xnuva, PIN, "src/randomx")
        upstream = normalize_upstream(inventory(args.randomx, UPSTREAM), duprezo, xnuva)
        results = [
            compare("Duprezo / shared vendor pin", duprezo, xnuva),
            compare("Duprezo / upstream", duprezo, upstream),
            compare("Shared vendor pin / upstream", xnuva, upstream),
        ]
    except (OSError, subprocess.CalledProcessError, ValueError) as error:
        print(f"BLOCKED: {error}", file=sys.stderr)
        return 2
    if not all(results):
        print("REVIEW REQUIRED: differences must be classified; no equivalence claim")
        return 1
    print("PASS: exact vendor equality and upstream equality after six pinned export omissions; not runtime qualification")
    return 0


if __name__ == "__main__":
    sys.exit(main())
