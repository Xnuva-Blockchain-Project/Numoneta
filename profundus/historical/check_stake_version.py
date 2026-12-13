#!/usr/bin/env python3
"""Read-only audit of Numoneta canonical historical header versions via local RPC."""
import argparse
import base64
import hashlib
import json
import pathlib
import urllib.request

GENESIS = "00000000230d6b389555e80e4523a32343531448ddd15fbc29c0fdc11dbb1538"
TIP = "000000008be329b7f5186e61c86367ece62db781374cc7c4fee46ba296b40025"
HEIGHT = 175168
MASK = 1 << 26

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cookie", required=True, type=pathlib.Path)
    p.add_argument("--port", default=23248, type=int)
    args = p.parse_args()
    auth = base64.b64encode(args.cookie.read_bytes().strip()).decode("ascii")
    url = f"http://127.0.0.1:{args.port}/"
    def rpc(method, *params):
        body = json.dumps({"jsonrpc":"1.0","id":"numt-audit","method":method,"params":params}).encode()
        req = urllib.request.Request(url, data=body, headers={
            "Authorization":"Basic "+auth,"Content-Type":"application/json"})
        with urllib.request.urlopen(req, timeout=60) as response:
            result = json.load(response)
        if result.get("error") is not None:
            raise RuntimeError(str(result["error"]))
        return result["result"]
    if rpc("getblockhash",0)!=GENESIS or rpc("getblockhash",HEIGHT)!=TIP:
        raise RuntimeError("Canonical historical anchors do not match")
    expected = TIP
    collisions = []
    counts = {}
    for height in range(HEIGHT,-1,-1):
        raw = bytes.fromhex(rpc("getblockheader",expected,False))
        if len(raw)!=80 or hashlib.sha256(hashlib.sha256(raw).digest()).digest()[::-1].hex()!=expected:
            raise RuntimeError(f"Header identity mismatch at {height}")
        version = int.from_bytes(raw[:4],"little")
        counts[version] = counts.get(version,0)+1
        if version & MASK:
            collisions.append({"height":height,"hash":expected,"version":version})
        expected = raw[4:36][::-1].hex()
    if expected != "00"*32 or rpc("getblockhash",HEIGHT)!=TIP:
        raise RuntimeError("Historical ancestry or checkpoint changed")
    print(json.dumps({"genesis":GENESIS,"tip":TIP,"height":HEIGHT,
        "headers":HEIGHT+1,"mask":hex(MASK),"version_counts":counts,
        "collisions":collisions,"pass":not collisions},indent=2))
    return 1 if collisions else 0

if __name__ == "__main__":
    raise SystemExit(main())
