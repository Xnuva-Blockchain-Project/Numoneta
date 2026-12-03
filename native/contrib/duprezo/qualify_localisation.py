#!/usr/bin/env python3
"""DPZE-005 review-only qualification; no native catalogue replacement."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

PIN = "7478ea690916d90806e13589dde6fabd38abb0a2"

def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args], text=True).strip()

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--module", required=True, type=Path)
    p.add_argument("--output", required=True, type=Path)
    p.add_argument("--lrelease", required=True, type=Path)
    p.add_argument("--plural-counts", type=Path)
    a = p.parse_args()
    module = a.module.resolve()
    coin = Path(__file__).resolve().parents[2]
    output = a.output.resolve()
    if output.is_relative_to(coin) or output.is_relative_to(module):
        p.error("Output must be outside both source trees")
    if git(module, "rev-parse", "HEAD") != PIN or git(module, "status", "--porcelain", "--untracked-files=all"):
        p.error("Exact clean module revision required: " + PIN)
    identity = json.loads((module / "identity/duprezo.json").read_text())
    expected = {"schema_version": 1, "project_id": "duprezo",
                "project_name": "Duprezo", "ticker": "DPZE",
                "base_unit_singular": "Princeps", "base_unit_plural": "Principes",
                "fallback_language": "en", "organisation": "XNUVA Blockchain Project"}
    if any(identity.get(k) != v for k, v in expected.items()):
        p.error("Unexpected presentation identity")
    native = coin / "src/qt/locale"
    before = {f.name: sha(f) for f in sorted(native.glob("*.ts"))}
    if not before:
        p.error("Native catalogues missing")
    output.mkdir(parents=True, exist_ok=False)
    results = {"module": PIN, "coin": git(coin, "rev-parse", "HEAD"),
               "native_before": before, "identity_sha256": sha(module / "identity/duprezo.json"),
               "steps": {}, "qm": {}}
    def step(label, cmd):
        with (output / (label + ".log")).open("w") as log:
            rc = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT).returncode
        results["steps"][label] = rc
        return rc
    review = output / "review"
    try:
        if step("module_tests", [sys.executable, "-B", "-m", "unittest", "discover",
                                "-s", str(module / "tests"), "-p", "test_*.py"]):
            return 1
        cmd = [sys.executable, "-B", str(module / "tools/batch_reconcile.py"),
               "--native-dir", str(native), "--common-dir", str(module / "common/inherited/qt"),
               "--template", str(native / "bitcoin_en.ts"), "--output", str(review)]
        if a.plural_counts:
            cmd += ["--plural-counts", str(a.plural_counts.resolve())]
            results["plural_counts_sha256"] = sha(a.plural_counts)
        blocked = step("reconcile", cmd)
        if step("qt_version", [str(a.lrelease.resolve()), "-version"]):
            return 1
        qm = output / "qm"
        qm.mkdir()
        for ts in sorted(review.glob("*.ts")):
            target = qm / (ts.stem + ".qm")
            rc = step("qt_" + ts.stem, [str(a.lrelease.resolve()), "-nounfinished", str(ts), "-qm", str(target)])
            if rc or not target.is_file() or not target.stat().st_size:
                blocked = 1
            else:
                results["qm"][target.name] = sha(target)
        if len(results["qm"]) != len(before):
            blocked = 1
        return int(bool(blocked))
    finally:
        after = {f.name: sha(f) for f in sorted(native.glob("*.ts"))}
        results["native_unchanged"] = before == after
        results["scope"] = "review compilation only; no runtime or release qualification"
        (output / "qualification.json").write_text(json.dumps(results, indent=2, sort_keys=True) + "\n")
        if before != after:
            raise RuntimeError("Native catalogue integrity changed")

if __name__ == "__main__":
    sys.exit(main())
