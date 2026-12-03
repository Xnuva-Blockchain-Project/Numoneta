#!/usr/bin/env python3
"""Compare normalized private evidence at identical fixed tips. No RPC."""
import argparse
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import re

HASH = re.compile(r"[0-9a-f]{64}")
BUCKETS = ("trusted", "untrusted_pending", "immature")

def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def amount(v):
    n = Decimal(str(v)) * 100000000
    require(n.is_finite() and n >= 0 and n == n.to_integral_value(), "Invalid amount")
    return int(n)

def identifier(v):
    require(isinstance(v, str) and HASH.fullmatch(v), "Invalid hash")
    return v

def integer(v):
    require(type(v) is int, "Expected integer")
    return v

def outpoint(row):
    require(integer(row["vout"]) >= 0, "Invalid output index")
    return identifier(row["txid"]), row["vout"]

def flag(v):
    require(type(v) is bool, "Expected boolean")
    return v

def script(v):
    require(isinstance(v, str) and re.fullmatch(r"(?:[0-9a-f]{2})+", v), "Invalid script")
    return v

def unique(rows, key, value):
    require(isinstance(rows, list), "Expected list")
    result = {}
    for row in rows:
        k = key(row)
        require(k not in result, "Duplicate evidence identifier")
        result[k] = value(row)
    return result

def normalize(data, mode):
    tip = identifier(data["tip"])
    height = integer(data["height"])
    require(height >= 88, "Historical mainnet evidence required")
    if mode == "wallet":
        balances = {k: {b: amount(data["balances"][k][b]) for b in BUCKETS}
                    for k in ("mine", "watchonly")}
        outputs = unique(data["outputs"], outpoint, lambda r: (
            amount(r["amount"]), flag(r["spendable"]), flag(r["solvable"]),
            flag(r["locked"]), flag(r["safe"]), integer(r["confirmations"]), script(r["scriptPubKey"])))
        transactions = unique(data["transactions"], lambda r: identifier(r["txid"]),
                              lambda r: (integer(r["confirmations"]),
                                         identifier(r["blockhash"]) if r["blockhash"] is not None else None,
                                         identifier(r["details_digest"])))
        ownership = unique(data["ownership"], lambda r: script(r["scriptPubKey"]),
                           lambda r: (flag(r["ismine"]), flag(r["iswatchonly"])))
        return tip, height, balances, outputs, transactions, ownership
    require(mode == "treasury", "Unknown mode")
    def reward(r):
        require(r["state"] in ("immature", "mature", "orphaned"), "Invalid reward state")
        require(0 <= integer(r["height"]) <= height, "Invalid reward height")
        if r["state"] != "orphaned":
            expected = "mature" if height - r["height"] + 1 >= 100 else "immature"
            require(r["state"] == expected, "Unexpected maturity")
        return (identifier(r["blockhash"]), r["height"], amount(r["amount"]),
                script(r["recipient_script"]), r["state"])
    rewards = unique(data["rewards"], outpoint, reward)
    return tip, height, rewards

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode", choices=["wallet", "treasury"])
    p.add_argument("original", type=Path)
    p.add_argument("candidate", type=Path)
    p.add_argument("--output", required=True, type=Path)
    a = p.parse_args()
    report = {"mode": a.mode, "scope": "normalized evidence comparison only; completeness not established"}
    try:
        require(a.original.resolve() != a.candidate.resolve(), "Independent files required")
        raw = [f.read_bytes() for f in (a.original, a.candidate)]
        report["inputs"] = [hashlib.sha256(x).hexdigest() for x in raw]
        old, new = [normalize(json.loads(x, parse_float=Decimal), a.mode) for x in raw]
        labels = ("tip", "height", "balances", "outputs", "transactions", "ownership") if a.mode == "wallet" else ("tip", "height", "rewards")
        report["checks"] = dict(zip(labels, (x == y for x, y in zip(old, new))))
        report["status"] = "MATCH" if all(report["checks"].values()) else "MISMATCH"
    except (ValueError, KeyError, TypeError, ArithmeticError, OSError) as exc:
        report.update(status="BLOCKED", reason=type(exc).__name__)
    with a.output.open("x") as f:
        json.dump(report, f, indent=2, sort_keys=True)
        f.write("\n")
    print(report["status"])
    return int(report["status"] != "MATCH")

if __name__ == "__main__":
    raise SystemExit(main())
