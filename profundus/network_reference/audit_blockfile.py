"""Read-only canonical historical block-file/header audit; not full block validation."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from legacy import (MAGIC, GENESIS, GENESIS_TX, TIP_HEIGHT, INTERVAL,
                    sha256d, genesis_header, check_work, decode_compact, next_bits)

CANONICAL_SHA256 = "77b005775f3d87429571a52b491aeadd0787b3350b3b96249fb1a169964cbf03"
TIP = "000000008be329b7f5186e61c86367ece62db781374cc7c4fee46ba296b40025"
CHAINWORK = "00000000000000000000000000000000000000000000000000048f2b9dfa1d51"


def audit(stream, *, expected_height=TIP_HEIGHT, expected_tip=TIP,
          expected_work=CHAINWORK, expected_digest=CANONICAL_SHA256):
    digest = hashlib.sha256()
    prev_hash = bytes(32)
    previous_bits = None
    times = []
    work = 0
    count = 0
    while True:
        frame = stream.read(8)
        if not frame:
            break
        if len(frame) != 8 or frame[:4] != MAGIC:
            raise ValueError(f"bad record framing at record {count}")
        size = struct.unpack_from("<I", frame, 4)[0]
        if not 81 <= size <= 4_000_000:
            raise ValueError(f"invalid record size at record {count}")
        block = stream.read(size)
        if len(block) != size:
            raise ValueError(f"truncated record {count}")
        digest.update(frame)
        digest.update(block)
        header = block[:80]
        height = count
        if height > expected_height:
            raise ValueError("unexpected continuation")
        if header[4:36] != prev_hash:
            raise ValueError(f"out-of-order or noncontiguous block at height {height}")
        timestamp, bits = struct.unpack_from("<II", header, 68)
        if height == 0:
            if block != genesis_header() + b"\x01" + GENESIS_TX:
                raise ValueError("genesis block mismatch")
        else:
            first_time = times[-INTERVAL] if height % INTERVAL == 0 else None
            if bits != next_bits(height, previous_bits, times[-1], first_time):
                raise ValueError(f"difficulty mismatch at height {height}")
            prior = sorted(times[-11:])
            if timestamp <= prior[len(prior)//2]:
                raise ValueError(f"median-time-past violation at height {height}")
        if not check_work(header, bits):
            raise ValueError(f"invalid proof at height {height}")
        work += (1 << 256) // (decode_compact(bits) + 1)
        prev_hash = sha256d(header)
        previous_bits = bits
        times.append(timestamp)
        if len(times) > 11:
            times.pop(0)
        count += 1
    observed = {"records": count, "height": count-1, "genesis": GENESIS,
                "tip": prev_hash[::-1].hex(), "chainwork": f"{work:064x}",
                "sha256": digest.hexdigest()}
    if (count != expected_height+1 or observed["tip"] != expected_tip
            or observed["chainwork"] != expected_work
            or observed["sha256"] != expected_digest):
        raise ValueError(f"canonical identity mismatch: {observed}")
    return observed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("blockfile", type=Path)
    args = parser.parse_args()
    with args.blockfile.open("rb") as stream:
        result = audit(stream)
    print(json.dumps(result, indent=2))
    print("PASS: canonical file and contiguous header audit; NOT transaction or UTXO validation.")


if __name__ == "__main__":
    main()
