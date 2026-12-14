# DPZE-002A — Initial repair branch audit
Date: 29 November 2026. Source-level review only; not runtime qualification.

## Preservation
DPZE-001 operator report records 11 original branches and three tags preserved, git fsck success, launch anchor 0d669d42e9810e0f5681d8b315a2bb1711265eb2, and checksummed reference inventory. Baseline a055ca1d9d128aaa6809e470514a181354b6c848. Original Xnuva repository and Duprezo introductory main remain separate. No force updates.

## GitHub comparison against exact baseline

| Reference (under reference/xnuva/) | Ahead / behind | Disposition |
| --- | --- | --- |
| docs/golden-standard-modernisation-handbook-v1 | 22 / 21 | Historical handbook; use current canonical GSH, preserve archive |
| docs/link-node-privacy-guide-20261123 | 1 / 14 | Review documentation only; current proxy gate remains mandatory |
| emergency/xnuva-branding-randomx-20261119 | 3 / 48 | Overlapping performance and UI repairs; do not merge wholesale |
| feature/shared-randomx-engine-20261121 | 3 / 15 | Earlier standalone extraction; evaluate current pinned independent module instead |
| fix/linux-gui-build-preset-20261119 | 0 / 16 | Ancestor; already in baseline history |
| fix/mining-rpc-launcher-20261108 | 0 / 21 | Ancestor; already in baseline history |
| fix/randomx-startup-performance-20261119 | 1 / 48 | All three changed files have identical Git blobs in baseline |
| integration/xnuva-main-randomx-branding-20261119 | 0 / 19 | Ancestor; already in baseline history |
| security/mining-chain-identity-guard | 0 / 27 | Ancestor; already in baseline history |
| ui/xnuva-core-rebranding-20261119 | 1 / 48 | Dialog and Breton sample identical; remaining catalogues require complete comparison |

Ancestry is not proof of surviving functionality. Divergence does not prove a patch is missing: the source may have been integrated via another commit. The performance branch 688cd74e5259bbf710740a45e135c771f6d977d6 has exact matching blobs for src/xnuva/randomx_context.cpp (4f20fbdd01b83df311d72529b587e350920c8473), src/bench/CMakeLists.txt (ee2c36be364b75f1453942c906ba1623bbc95df8) and src/bench/xnuva_randomx_startup.cpp (28c9897188de548250392fae1e612b045c7367a5). The UI branch dialog blob afd34af80cf1322c9b55ae620709a5968c9815bf and Breton catalogue aa6a44e98647176c7d7c61028993f0d3868cbbb9 match. No code merge authorised by this audit.

## Protected functional identity
Retain original XNUVA genesis and launch tag, SHA256d block identifiers, exact RandomX v2 variant and seed schedule, ASERT, 120s block target, 25 initial subsidy, 1,000,000 reward-bearing block halving, 100-block maturity, 50 million MAX_MONEY, eight decimals, SegWit and Taproot, keys, address prefixes, existing Bech32 HRP and signed-message domain, ports and message magic. Verify all values against authoritative source and historical replay rather than rely on this summary. No change to monetary policy or PoW activation. The display identity may change separately after functional qualification; maintain legacy URI/configuration/wallet migration compatibility. Do not import Aurzola's Taproot restrictions.

## Next gates
DPZE-002B: exhaustive remaining branch file and test comparison; check later changes to ancestor repairs; inspect miner, RPC, wallet and RandomX context; record exact protected-source manifest and source-level decisions.
DPZE-003: compile exact functional candidate and independently run regressions, mining, SegWit/Taproot spending, wallet recovery, independent peer acceptance and historical replay.
DPZE-004: evaluate pinned shared RandomX adapter in isolation; require raw digest parity across variants, modes, seeds, header serialization, target comparisons and historical chain validation. No silent replacement.
DPZE-005/006: modular localisation, Roman identity and packaging, followed by renewed qualification.
DPZE-007: Golden Standard production gates, proxy, explorer/treasury, cross-machine, sustained operation and rollback.

Aurzola production qualification remains immediate priority. No test PASS inferred for Duprezo from another coin. No deployment or release authorised.
