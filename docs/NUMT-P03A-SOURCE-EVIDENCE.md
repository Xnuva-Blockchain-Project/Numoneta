# NUMT-P03A — Historical source recovery evidence

Date: 2026-12-03. Operator-provided terminal transcript from the development machine; not independently executed by the document author.

## Observations
- Historical reconstruction HEAD: 8b821d120b6331cb9ac83c764863e032f567b776.
- Working tree status: empty (git status --short).
- Commit subject: Recover original AMLToken monetary and maturity rules.
- Historical MAX_MONEY: 200000000 * COIN.
- Subsidy halving interval: 800000.
- Coinbase maturity: 20.
- Height-1 allocation in GetBlockSubsidy: 145000000 * COIN.
- Existing bitcoind SHA256: 28bf755af53c784b3ab47d7838c65952d6a97031d103006cf58f893edb4f1aae.
- Existing bitcoin-cli SHA256: 5ca9888fbfd9002fe88d0e441a729f1e5c333c573bb7ff8ef47312b42417bfc0.

Result: PASS for locating the exact historical reference revision and clean working tree. Binary hashes are observations, not proof of a fresh reproducible build.

## Existing GitHub qualification
- Numoneta foundation at 150dc7f22198e686820ec04dc5aa9871892276ba: workflow 47118987245 completed successfully.
- Restitution reference arithmetic at f89060f927bd0e1ec830ef8d9412c41b043cd34b: workflow 47118615334 completed successfully.

This supersedes only the source-location blocker recorded in the earlier checkpoint and module manifest: the exact revision has now been found locally. Its source has not been imported or published. Licensing, attribution, provenance, canonical historical block artifact verification, donor-core selection and native replay remain outstanding. Historical consensus and production activation remain unchanged. No private wallet data is included in this record.
