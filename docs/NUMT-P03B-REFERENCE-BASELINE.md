# NUMT-P03B — Historical reference baseline
2026-12-03; operator-provided development-machine inspection transcript.

- Exact clean reconstruction commit: 8b821d120b6331cb9ac83c764863e032f567b776.
- Git tree: 895a0a87a722781f957788d9ed46f0b203ecb77f.
- Upstream ancestry: Bitcoin Core e278f86c53; six subsequent reconstruction commits, including genesis, network identity, consensus parameters, modern build compatibility, decentralized network documentation and recovered monetary/maturity rules.
- COPYING contains the Bitcoin Core MIT licence and 2009–2017 copyright notice. Preserve that notice and all inherited attribution. This is evidence of the upstream licence, not blanket clearance for any original AMLToken third-party material; review the reconstruction delta before publication.
- Exact historical subsidy function: height 1 returns 145000000 * COIN; otherwise returns 100 atomic units when height / 800000 <= 63, zero thereafter. This is not a conventional right-shift halving schedule. Historical coinbase maturity 20; MAX_MONEY 200000000 * COIN.
- Canonical recovered block file SHA-256: 77b005775f3d87429571a52b491aeadd0787b3350b3b96249fb1a169964cbf03; matches historical recovery evidence.

Result: PASS for reference identity, observed upstream licence, historical subsidy extraction and canonical artifact checksum. No new replay, publication of source or native integration is claimed. Source delta review, attribution clearance and modern donor import remain open.

Development donor candidate: Duprezo Profundus 7358da42794374684bad291db1dd463d40720d97, chosen for its pinned unified RandomX adoption and commonality foundation. Its chain identity, activation rules, wallet settings and network configuration are not Numoneta's. Import on an isolated engineering branch only; no donor binaries may be run against Numoneta or historical data. Preserve donor Git ancestry and licence. Production activation remains disabled.
