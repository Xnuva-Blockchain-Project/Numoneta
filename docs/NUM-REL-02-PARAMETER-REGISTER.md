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
