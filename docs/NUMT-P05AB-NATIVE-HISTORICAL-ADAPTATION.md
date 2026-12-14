# NUMT-P05A/B — Native historical adaptation, source-only checkpoint

Historical reference: AMLToken-Revival commit 8b821d120b6331cb9ac83c764863e032f567b776, published reference branch. Modern donor: Duprezo 7358da42794374684bad291db1dd463d40720d97, exact import commit 64cb72b4202e7cc8ffa77041c187b6e5fa2832f4.

Changes in native source:
- Unconditional CMake configuration lock to prevent creation of runnable binaries while historical consensus adaptation is incomplete.
- Mainnet-only historical consensus flag, false by default for other donor chain types.
- Historical genesis transaction, header, expected hashes, mainnet magic, P2P port, Base58 and extended-key prefixes, 60-second spacing, 600-second timespan, historical BIP34/65/66 heights and proof limit restored.
- Donor mainnet discovery and assume-valid/minimum-work anchors removed; Taproot disabled in historical candidate. numt Bech32 HRP is a proposed revival identity, not historical evidence.
- Historical difficulty uses the native exact interval arithmetic instead of ASERT.
- Historical subsidy, SHA256d header proof routing, exact adopted boundary hash and rejection of later headers added to the inspected validation path. No revival issuance.

Open gates: CSV/SegWit original BIP9 activation state (interim disabled sentinels are NOT accepted historical consensus); original script flags including BIP16 and exceptions; full monetary-range and maturity audit across consensus, wallet and mempool; all other RandomX proof call sites including storage/network/mining; header pre-sync and trust assumptions; non-main donor chain identity; RPC/datadir isolation; native compilation, native unit tests and complete historical replay. No runnable or releasable client is claimed. The current build lock remains until these gates are addressed, not bypassed. Standalone references remain qualified separately. No live services, wallets or archival files modified.

Source edits are committed, not compiled or independently qualified. No production activation approved.
