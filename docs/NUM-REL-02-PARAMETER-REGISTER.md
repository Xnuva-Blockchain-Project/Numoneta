# NUM-REL-02 — Mainnet alpha parameter decision register

13 December 2026. Owner GO following the consolidated proposed parameter table. This register records policy decisions, not activation or qualification.

Baseline: 4688fa19e17eae3cbaeca5aad6b7519df332582a. Preserve canonical history through 175168 and accepted replay evidence.

| Parameter | Decision |
|---|---|
| Lifetime cap | 555000000 NUMT |
| Ordinary ceiling including historical issuance | 300000000 NUMT |
| Conditional unissued HRR allowance | 255000000 NUMT |
| Historical issuance | 145000000.175167 NUMT |
| Remaining ordinary headroom | 154999999.824833 NUMT |
| Emission horizon | 256 years |
| Mining/staking allocation | 61.8% / 38.2% |
| Development contribution | 5% of new ordinary subsidy, rounded down to atomic unit |
| Development fee levy | None |
| Target spacing | 120 seconds |
| ASERT half-life | 43200 seconds |
| First RandomX block | 175169 |
| Shield activation height | 175169 |
| Shield protected cost / block budget | 1 / 16 |
| Additional premine / tail issuance | None / none |
| P2P / private RPC | 23247 / 23248 |

The allocation percentages require an exact deterministic schedule and interpretation across proof lanes; do not assume observed block frequency equals issuance allocation. The emission horizon is not an executable subsidy formula. No staking eligibility originates from historical, development, restitution or fee value. Preserve the approved selective staking policy.

Outstanding exact decisions: initial subsidy and reduction schedule, partial final subsidy, initial RandomX target/limit/seed parameters, staking activation and maturity, minimum eligibility and proof target, mixed-output allocation and fee/age rules, exact public development destination script, Shield encoding confirmation, HRR authentication/activation/conflict/oversubscription rules. Reconcile authoritative prior records first. No recipient invention, discretionary reserve issuance or premature activation.

Integration: reuse pinned qualified modules and existing NUMT adapters, including detached proof framing from NUM-REL-02A. Wire admission, proof-aware fork selection, undo/recovery, producer, wallet and Shield guards and authenticated HRR accounting in one coordinated batch. Stake grants zero PoW chainwork. Verify historical byte compatibility with retained bit-26 zero-collision evidence; repeat full replay only if materially affected. Keep offline qualification and guarded operational profile separate. Do not change mainnet flags merely to bypass safety gates.

Build #120 is evidence for the framing checkpoint, not final distribution. Package all three platforms only from the final qualified source. Independent review and explicit publication approval remain required. This documentation commit does not change executable consensus or authorise deployment.

## NUM-REL-04 — owner delegated remaining technical choices

13 December 2026. Owner explicitly authorised the best and fairest solutions for the outstanding points, without another general approval round. Adopt forward mining maturity 256, staking maturity 512, minimum eligible stake 1 NUMT; preserve historical maturity. Keep existing NUMT work target/limit 0x1f07ffff pending real calibration, RandomX epoch 2048 and lag 64 (first seed height 174080). Stake target 0x1d0174b7 with issuance clamp, mask 15, damped 16-interval retarget. Overall 120 seconds, bootstrap work 120 seconds, hybrid work/stake target intervals 194/314 seconds. Work ASERT remains 43200s; work-lane anchor/counter wiring must be completed before activation.

Adopt Uminta's six-phase exact cumulative emission arithmetic scaled to 67,276,800 forward blocks, 11,212,800 per phase, 256 steps per phase, weights 1618/1000/618/382/236/146 over 4000. First gross allowance 6.70555235 NUMT, last scheduled height 67451968, zero thereafter. 5% rounded down on actual ordinary issuance, remaining public ceilings 61.8/38.2. No category reallocation. The forward gross envelope and category-cap helper are implemented; native per-category counters, actual reward routing and maturity enforcement still require integration. The approved historical chain and unissued HRR reserve are unchanged.

For HRR-A/B, authenticate a common non-overlapping entitlement universe, reconcile publicly and fix a globally reconciled allocation manifest before any oversubscribed payouts. Pay exact claims if total <= reserve; otherwise proportional to verified value with largest-remainder atomic allocation, ascending canonical ID as tie-break. No claim expiry: fixed entitlements may be redeemed indefinitely; no first-come advantage, discretionary top-up, development allocation or new stake eligibility. Allocation arithmetic implemented; authenticated evidence/manifest and native atomic claim/undo integration remain held. An unresolved entitlement universe must not be treated as a final cohort.

No authoritative NUMT development receiving script found. Do not copy Uminta's address, fabricate a recipient or expose keys. Recover the owner-controlled public script or establish custody locally. Forward activation stays false until native integration and qualification; these choices are authorised, not evidence of operational acceptance.
