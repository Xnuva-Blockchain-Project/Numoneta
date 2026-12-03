# NUMT-P04A — Native donor compatibility inventory

Read-only inspection of Duprezo Profundus at 7358da42794374684bad291db1dd463d40720d97. Not a native source import or build. Historical reference branch is not yet visible on GitHub.

| Donor location | Observed incompatible assumption | Required Numoneta adaptation |
| --- | --- | --- |
| src/kernel/chainparams.cpp | Duprezo genesis, 1M subsidy interval, 120s target, network magic e3fca792, port 29444, address prefixes, assumevalid/chainwork, Taproot always active | Derive historical parameters from exact reconstruction; isolate network and deployments; never inherit foreign trust anchors |
| src/consensus/amount.h | MAX_MONEY 50M | Historical 200M range and separately qualified revival-era limits; verify all callers, do not equate range predicate with aggregate supply enforcement |
| src/consensus/consensus.h | Coinbase maturity 100 | Preserve historical 20-block maturity and define any future change with an explicit activation rule; audit consensus, mempool, wallet maturity |
| src/pow.cpp | Native ASERT schedule anchored to genesis | Reproduce original historical difficulty algorithm, then separately qualify any revival retarget |
| src/validation.cpp | Duprezo subsidy and contextual post-genesis RandomX | Historical height-1 allocation and exact ordinary subsidy, historical proof-of-work and contextual checks, separately gated revival RandomX |
| src/wallet/wallet.cpp | BerkeleyDB-to-SQLite migration path present | Qualify with isolated legacy wallet copy, watch-only fixture first; no original wallet changes |

Additional gates: verify block/header serialization and historical script deployments, historical chainwork, checkpoints and chain selection; wallet address encodings; RPC and P2P identity; donor tests and trust assumptions; forward-only transition. Historical height 175168 and exact adopted tip must match native replay. No new issuance or PoS/HRR until independent qualification. Donor must not start networking or open historical data until these controls are implemented.

No repeated standalone module tests requested by this documentation-only checkpoint. Exact legacy reference push and full donor import still outstanding.
