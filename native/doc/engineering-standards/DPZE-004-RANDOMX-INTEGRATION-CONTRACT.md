# DPZE-004 — Shared RandomX integration contract
29 November 2026 — source preparation only; DPZE-002B remains open.
Authority: [GS-MOD-001](https://github.com/Xnuva-Blockchain-Project/Golden-Standard-Modernisation/blob/main/standards/MODULAR_FIRST_ENGINEERING.md).

## Candidate and provenance
Original Duprezo baseline a055ca1d9d128aaa6809e470514a181354b6c848.
Candidate shared foundation revision 546a21488dc3a03588094b4e9bdff6535534bcef (used in Denzuve experimental release; not production-qualified for Duprezo).
Its CMake dependency pin is XNUVA 853a3171ece198f60b5125a16dca83d68a8f53c3.
Upstream RandomX v2.0.1 resolves to aaafe71322df6602c21a5c72937ac284724ae561.
Five sampled blobs match across all three vendor sources (Duprezo baseline, shared foundation's XNUVA pin and upstream tag):
| Relative vendor path | Blob |
|---|---|
| src/randomx.cpp | 32790289eef2ba8f66641df1f8a19b0f6a0cdc89 |
| src/configuration.h | aac8914e0e8a52319600169bcc64b6cd9c967565 |
| src/randomx.h | 6307698318c167ce2fd648de93adae5a2c776f34 |
| CMakeLists.txt | 3d34e2fe8c206af2fe09f52b5a1349cf64e958b6 |
| LICENSE | b1572ae82433af4b6985acc80f8fdc7c8d1768b4 |
Full tree comparison remains mandatory; no dependency substitution authorised by samples.

## Static API review
Shared foundation exposes LightHasher, FullHasher, raw 32-byte Digest and 80-byte header helper; keeps seed/target/activation logic outside engine. Reviewed engine.cpp blob befbe42599668d6e97700a7a3973602e7d2b81b0, header a2031a8d65eedf5fc1265a0e950e52b840fc39c3, CMake 4b23fc77a390548101c18c3230050887bdb8d17e.
| Concern | Inherited Duprezo | Candidate foundation | Required action |
|---|---|---|---|
| Validation VM | Separate VM per hash, machine-recommended flags with fallback | One portable VM per LightHasher, serialized mutex access | Qualify parity, concurrent throughput, startup and contention; improve shared engine if necessary |
| Mining | Dedicated optimized light VM per nonce search | Portable light or full-memory workers | Preserve low-memory mining; measure optimized and full modes separately |
| Local resource errors | Typed RandomXResourceError | Generic runtime_error on allocation failure | Define explicit adapter or shared typed error contract; never classify local failure as invalid work |
| Seed cache | Coin-owned LRU keyed by height and block ID | Caller supplies raw seed | Retain coin-owned cache/ancestry policy |
| Build | Vendored randomx target | Adds or fetches its own randomx target | Exactly one verified vendor target; avoid duplicate CMake target and offline network fetch |
| Consensus | Genesis SHA256d exception; contextual V2 thereafter | No consensus rules | Keep all coin adapter behavior unchanged |

## Required qualification register (all OPEN)
RX-DPZE-01 Full recursive vendor tree and licence comparison, pin exact shared revision.
RX-DPZE-02 Offline build and single RandomX target, independent build hashes.
RX-DPZE-03 Raw seed bytes, 80-byte header, raw digest and target endian equivalence.
RX-DPZE-04 Historical block IDs and genesis exception, valid/invalid compact target boundaries.
RX-DPZE-05 Epoch boundaries 2112/2113 and 4160/4161; competing branch seeds; sequential unindexed headers.
RX-DPZE-06 Portable versus optimized light and full-memory parity; wrong-seed and malformed header tests.
RX-DPZE-07 Concurrent validation, cache eviction, worker lifetime and resource failure classification.
RX-DPZE-08 Nonce exhaustion and mining/validation digest guard, wallet credit and maturity.
RX-DPZE-09 Historical replay with assumevalid disabled, independently accepted blocks, reorg/restart/reindex.
RX-DPZE-10 Compare startup and throughput against original implementation on equivalent hardware; reject unexplained regressions.
RX-DPZE-11 Treasury/explorer, cross-machine, sustained operation and rollback.
RX-DPZE-12 Review exact candidate and separate release approval.

## Integration decision
Shared module is the intended destination. Improve generic engine functionality centrally instead of forking it into Duprezo. Retain original runtime path until isolated compatibility is demonstrated; no automatic fallback that masks digest mismatch. Any test build selector must be explicit and production release must have one qualified consensus path. No new activation height for a demonstrably equivalent refactor. Do not import RandomX-Q. No production change, build or test PASS claimed. This contract does not close DPZE-002B or authorize skipping DPZE-003.
