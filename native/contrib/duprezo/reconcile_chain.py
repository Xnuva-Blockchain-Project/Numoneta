#!/usr/bin/env python3
"""Compare independently exported, fixed-tip chain evidence; never contact nodes."""
import argparse
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import re

GENESIS = "0000410149e74469ea857100515f786d4bff7fdaf05863ca1b0948cf8f049f9f"
ANCHOR = "5e4a861d0237fccca85b9a1673c5429c436ae8f3bc453864d9dc335e9f1070cd"
HEX = re.compile(r"[0-9a-f]{64}")

def load(path):
    return json.loads(Path(path).read_text(), parse_float=Decimal)

def amount(value):
    n = Decimal(str(value)) * 100000000
    if not n.is_finite() or n < 0 or n != n.to_integral_value():
        raise ValueError("Invalid exact atomic amount")
    return int(n)

def require(condition, message):
    if not condition:
        raise ValueError(message)

def validate(root):
    chain = root["blocks"]
    info = root["blockchain"]
    utxo = root["utxo"]
    require(info["chain"] == "main", "Not mainnet evidence")
    require(type(info["blocks"]) is int and info["blocks"] >= 88, "Missing historical anchor")
    require(len(chain) == info["blocks"] + 1, "Incomplete height inventory")
    require(info["headers"] == info["blocks"], "Headers and blocks diverge")
    require(info["initialblockdownload"] is False, "Replay not complete")
    require(info["pruned"] is False, "Pruned evidence not accepted")
    previous = None
    ids = set()
    for height, block in enumerate(chain):
        require(block["height"] == height, "Non-contiguous heights")
        require(HEX.fullmatch(block["hash"]), "Invalid block identifier")
        require(block["hash"] not in ids, "Repeated block identifier")
        require(block.get("previousblockhash") == previous, "Broken ancestry")
        require(HEX.fullmatch(block["merkleroot"]), "Invalid Merkle root")
        require(type(block["nTx"]) is int and block["nTx"] > 0, "Missing transaction count")
        ids.add(block["hash"])
        previous = block["hash"]
    require(chain[0]["hash"] == GENESIS and chain[88]["hash"] == ANCHOR, "Historical identity mismatch")
    require(info["bestblockhash"] == previous == utxo["bestblock"], "Inconsistent snapshot tip")
    require(utxo["height"] == info["blocks"], "UTXO height mismatch")
    require(HEX.fullmatch(utxo["hash_serialized_3"]), "Missing serialized UTXO digest")
    require(type(utxo["txouts"]) is int and utxo["txouts"] >= 0, "Invalid output count")
    require(type(utxo["transactions"]) is int and utxo["transactions"] >= 0, "Invalid transaction count")
    return {
        "height": info["blocks"], "tip": previous,
        "chainwork": info["chainwork"], "txouts": utxo["txouts"],
        "transactions": utxo["transactions"],
        "atomic_total": amount(utxo["total_amount"]),
        "hash_serialized_3": utxo["hash_serialized_3"],
        "headers": [{k: b[k] for k in ("height", "hash", "merkleroot", "nTx")} for b in chain],
    }

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("original", type=Path)
    p.add_argument("candidate", type=Path)
    p.add_argument("--output", required=True, type=Path)
    a = p.parse_args()
    report = {"scope": "offline evidence comparison only; no independent replay proven"}
    try:
        require(a.original.resolve() != a.candidate.resolve(), "Independent files required")
        report["inputs"] = [hashlib.sha256(f.read_bytes()).hexdigest() for f in (a.original, a.candidate)]
        old, new = validate(load(a.original)), validate(load(a.candidate))
        report["checks"] = {k: old[k] == new[k] for k in old}
        report["original_height"] = old["height"]
        report["candidate_height"] = new["height"]
        report["original_tip"] = old["tip"]
        report["candidate_tip"] = new["tip"]
        report["original_atomic_total"] = old["atomic_total"]
        report["candidate_atomic_total"] = new["atomic_total"]
        report["status"] = "MATCH" if all(report["checks"].values()) else "MISMATCH"
    except (ValueError, KeyError, TypeError, ArithmeticError, OSError) as exc:
        report.update(status="BLOCKED", reason=str(exc))
    with a.output.open("x") as f:
        json.dump(report, f, indent=2, sort_keys=True)
        f.write("\n")
    print(report["status"])
    return int(report["status"] != "MATCH")

if __name__ == "__main__":
    raise SystemExit(main())
