# NUM-REL-05 — Reconciliation of Dot's independent native integration review

Review basis: NUM-REL-03, 13 December 2026, audited head ecaf4b032e1c0a6d2c3723b204014cab60049d59.
Donor basis: Uminta 5ecd577a883e79e3a6e3755f67e96973e1a85446.
Branch: development/christmas-alpha-20261211.
This is lead-engineering source reconciliation, NOT independent sign-off or a qualification pass.

| Finding | Disposition at this checkpoint |
|---|---|
| Historical PoW and serialization | Retain accepted historical replay through 175168 and zero bit-26 collision evidence; no replay rerun. |
| Forward proof scope | Profile/genesis/height gated; separate raw compact-work arithmetic; focused regression source updated. Execution pending. |
| Index/reload and block reads | 38627c7 uses stake-aware indexed signature checks, parent/undo evidence and forward metadata reconstruction rather than marker-only bypass. Full restart/reorg evidence pending; pruning compatibility not established. |
| Header relay/compact/full thresholds | 38627c7 uses authenticated full-block admission with bounded sequential fallback and no header-only forward promotion. Peer sync and competing branch execution pending. |
| Equivalent time and target | Historical 60s; configured bootstrap 120s and selected work-lane 194s after first stake; work ASERT anchor moves to last work at transition; work counter excludes stake. Target and cadence regressions pending. |
| Interface/fuzz callers | Earlier source corrections retained. Compile/execution evidence pending at exact combined head. |
| Authenticated connection and selection | d635885 native connection plus 38627c7 pre-admission, deterministic ordering, stored-record comparison and bounded disposable branch reconstruction. Execution pending. |
| Undo/restart/reorg | Retain atomic chainstate records and shared eligibility reconstruction, added indexed proof check; interruption and divergent branch tests pending. |
| Wallet and producers | Native maturity integrated; protected preview/inventory now uses the same origin-based rule; pre-sign/pre-persist output/input readiness checks added. Complete normal runtime, staking producer lifecycle, desktop controls and operational acceptance remain open. |
| Shield | Retain matched provider/codec and existing native adapters. Approved Shield profile configured for 175169, cost 1/budget 16; witness enforcement is forward-only and custody follows synchronized active verified history. Full-client revival builds now compile the active forward profile and allow guarded normal startup. First native admission audits the canonical boundary UTXO set for reserved-output collisions; actual mainnet acceptance and custody/restart evidence remain pending. |
| HRR | Deterministic allocation and shared preview retained. Native work-coinbase redemption path validates a consensus-fixed reconciled manifest, claimant signature and exact output; format-3 branch records persist claim deltas and separate reserve totals; recovery re-derives payout provenance and rejects repeats. Native producer and local signed-claim RPC use the same parser and authenticated parent; no live manifest or approved HRR activation height exists; no live claim or reserve minting. Source execution and scale qualification pending. |
| Parameters | Preserve approved monetary caps, six-phase schedule, proof allocations, maturity, target timings, Shield height/budget and ports. No reopened policy decisions. Owner-supplied development recipient resolved 13 December 2026: TBQoTp3BkcYmJn7TKUWTdSAkHoP2z6CPLN; Base58Check and exact P2PKH script independently matched. Forward activation and qualification remain pending. |
| Release evidence | No claim of qualification at this checkpoint. Execute focused native Linux tests and compile affected fuzz targets at the completed exact candidate, then operational evidence and matching final distribution on all three platforms. |

Build automation: 493b163 removed push-triggered cross-platform builds; use explicit targeted dispatch and one final three-platform matrix only. No new build started by this reconciliation.

Overall: NO-GO to publish until remaining implementation and targeted evidence are complete and Dot has independently reviewed the exact candidate. No changes to live nodes, existing wallets, main or release tags.

## Development treasury destination

Owner supplied the public address and script from a locally generated encrypted secp256k1 key on 13 December 2026. The 25-byte P2PKH script is `76a9140fcf4aa8a4f973763624bc96d9d1e9bb2c2aff9a88ac`. Address checksum, network prefix 65, and script payload verified independently. No private material was requested or committed. The existing 5% issuance rule is unchanged; no live activation, payment, or build dispatch is implied.
