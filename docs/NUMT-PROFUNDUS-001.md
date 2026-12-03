# NUMT-P01/P02 — Profundus foundation and qualification checkpoint

## Engineering baseline
- Shared candidate revisions are in ProfundusModulePins.json, inherited from Duprezo's frozen candidate manifest, with Numoneta-specific HRR and PoS references added. Candidate pins are not proof of native compatibility.
- Unified RandomX candidate: 9140db3fa502c01dc7459729b582b2dc69ddb5da.
- The native core donor candidates are Aurzola and Duprezo at exact revisions recorded in the manifest. Neither donor's chain parameters or genesis may be carried into Numoneta as its own. Final donor selection and full-source import remain outstanding.
- AMLToken's exact clean reconstruction revision 8b821d120b6331cb9ac83c764863e032f567b776 and the canonical block artifact must be recovered and licence/provenance verified. The connector could not fetch that revision. Do not replace or publish uncertain historical source.
- Adopted historical tip and UTXO reconciliation are documented in docs/NUMT-AUDIT-01.md. That dated audit retains its then-provisional 500M/200M allocation; current policy supersedes those two numbers only.

## Current policy
555M hard cap; 300M ordinary ceiling; 255M conditional unissued reserve. Historical ordinary supply reconciliation: 145000000.17516700, excluding the unspendable genesis reward; conservative future ordinary headroom: 154999999.82483300. All new ordinary subsidies share the same headroom; candidate 5% development split rounded down per subsidy. No new premine, no tail emission, no reserve activation without verified uncompensated entitlement and unified cross-category deduplication.

Selective staking and reduced market fungibility are deliberate policy decisions to encourage the revival, not a defect to hide. All balances are transferable at the same face denomination; staking-eligible units may attract an independent market premium or discount. No price guarantee. Wallet, explorer and trading integrations must clearly expose eligible amounts. Historical, restitution and development subsidy outputs have zero eligible value. No transferable independent staking-right token.

## Executable foundation
The standalone C++20 candidate policy adapter enforces ordinary subsidy bounds and computes a candidate 5% split. Its transaction helper allocates eligible value to outputs in serialized order, destroys any eligible remainder paid as fees, and rejects invalid amounts. This allocation and fee treatment are engineering candidates, not final consensus rules. The helper does not authenticate inputs, enforce staking maturity, validate scripts, operate a UTXO set, or authorize issuance. All activation flags are false. No native core code is changed.

The GitHub workflow builds the adapter and checks the historical research arithmetic. An isolated runner fetches exactly pinned modules, builds and tests eight standalone contracts in dependency order and checks checkout cleanliness. This is deliberately not a RandomX engine or native full node qualification. Any missing dependency or contract failure blocks progression; do not claim a PASS before the workflow completes.

## Next gates
P03: recover legacy source and blocks; choose and import a modern Profundus source baseline preserving attribution.
P04: implement original chain identity and historical consensus; replay through adopted tip; independently reconcile exact UTXO state.
P05/P06: native ordinary issuance, deterministic monetary and eligible-value accounting, wallet/DB migration, undo and restart.
P07/P08: native unified RandomX and difficulty resilience, isolated mining acceptance; forward-only activation design.
P09+: network, PoS, HRR, Quantum Shield and other integrations with separate security gates; preserve existing wallets and balances. Mainnet remains disabled until Golden Standard evidence and explicit approval.
