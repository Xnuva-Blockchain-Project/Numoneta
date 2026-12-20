# EuropaZeus Beta Rocket Programme
## Engineering Strategy and Reference-Architecture Reconciliation Report

**Document:** EZ-BETA-ROCKET-REC-01  
**Programme:** EuropaZeus Beta Rocket Programme  
**Status:** Adopted engineering direction; source-level reconciliation pending  
**Scope:** Seven EuropaZeus cryptocurrency clients  
**Development target:** Existing `development/beta` branches only  
**Alpha baseline:** Published Alpha releases remain preserved and unchanged

---

## 1. Executive decision

EuropaZeus will concentrate Beta engineering on **two reference Rockets**, representing the ecosystem's two consensus system types:

1. **Rocket 01 — Aurzola:** pure Proof of Work (PoW).
2. **Rocket 02 — Uminta:** hybrid Proof of Work and Proof of Stake (PoW + PoS).

The remaining five cryptocurrencies will be reconciled against the appropriate reference architecture. Common, qualified engineering corrections will be propagated where applicable, while each coin's historical identity, consensus rules and distinctive monetary policy remain protected.

The immediate first activity is a read-only, source-level reconciliation. We will establish what is genuinely different, why each difference exists, what must remain distinct, what should be configurable, and what should be standardised. No code changes should be made merely on the basis of assumptions or this strategy document.

The programme is based on the principle that the clients build upon established blockchain software and inherited engineering. The current operational problems are to be investigated as specific defects, not treated as proof that the underlying architecture is fundamentally unsound.

## 2. The seven-Rocket fleet

| Rocket | Cryptocurrency | Ticker | System type | Engineering relationship |
|---|---|---|---|---|
| 01 | Aurzola | AUZV | Pure PoW | Primary PoW reference |
| 02 | Uminta | UMTA | PoW + PoS | Primary hybrid reference |
| 03 | Denzuve | DZUV | Pure PoW | Reconcile against Aurzola |
| 04 | Numoneta | NUMT | Pure PoW | Reconcile against Aurzola |
| 05 | Duprezo | DPZE | Pure PoW | Reconcile against Aurzola |
| 06 | Asveru | ASV | PoW + PoS | Reconcile against Uminta |
| 07 | Sestovi | SEZQ | PoW + PoS | Reconcile against Uminta |

**Fleet structure:** seven independent cryptocurrencies, two reference architectures and one common modular engineering foundation.

The reference relationship is an engineering model, not an instruction to make the coins identical or to overwrite their independent histories.

## 3. Programme objectives

- Establish the actual source-level relationship between all seven clients.
- Identify justified consensus, historical, identity and configuration differences.
- Identify unnecessary implementation divergence.
- Identify defects revealed by Alpha mainnet operation and other qualification evidence.
- Standardise common implementations where technically and consensually safe.
- Correct root causes rather than accumulating temporary workarounds.
- Qualify corrections on the reference Rockets before propagating them.
- Verify every downstream coin independently after applicable corrections.
- Improve operational reliability through repeated deployment, observation, diagnosis, correction and relaunch.

## 4. What must remain diverse

The following are coin-specific and must not be homogenised merely to achieve source-code similarity:

- Genesis blocks, chain identifiers and historical blockchain data.
- Historical consensus rules and valid historical transaction/block interpretation.
- Monetary policy, supply limits, emission schedules and reward structures.
- Treasury, development and fee-allocation policies.
- Coin-specific block timing, difficulty parameters and consensus activation heights.
- Network identity, address prefixes, ports and seed infrastructure.
- Coin-specific branding and presentation.
- Any other parameter or rule whose alteration would change the coin's established identity, economic policy, consensus or historical compatibility.

Where practical, differences that are genuinely parameter-only should be represented as explicit, validated configuration rather than duplicated implementation. This must not turn consensus-critical settings into unsafe runtime switches.

## 5. What should be standardised

Subject to source inspection, consensus compatibility and qualification, the following are candidates for common implementation:

| Subsystem | Standardisation objective |
|---|---|
| Modular foundation | Consistent shared module boundaries and integration contracts |
| RandomX | Common PoW implementation and lifecycle management where activated |
| CPU mining | Common miner readiness, resource management, reporting and recovery behaviour |
| Proof of Stake | Common hybrid staking implementation across Uminta, Asveru and Sestovi |
| Quantum Shield | Consistent security implementation and activation safeguards |
| P2P networking | Common peer handling, discovery, synchronisation and reconnection behaviour |
| Block and transaction validation | Common code where consensus semantics are genuinely equivalent |
| Difficulty and work handling | Shared algorithms where historical rules and parameters permit |
| Blockchain storage | Common storage behaviour and integrity checks where compatible |
| Wallet infrastructure | Common wallet behaviour with explicit legacy compatibility adapters |
| RPC | Consistent interfaces, error handling and operational semantics |
| GUI | Consistent user-facing functionality and mining/staking controls |
| Diagnostics | Common structured logging, status reporting and failure visibility |
| Build and packaging | Common reproducible build, platform and release procedures |
| Recovery | Common restart, stale-tip recovery and operational resilience principles |
| Testing | Shared regression suites plus coin-specific consensus and historical tests |

Standardisation does not mean forcing identical consensus behaviour where the chains differ. Shared code must preserve the correct coin-specific rules.

## 6. Difference classification

Every material difference discovered during reconciliation must be recorded using this classification:

| Code | Classification | Required treatment |
|---|---|---|
| D1 | Essential historical or consensus difference | Preserve and document |
| D2 | Parameter/configuration difference | Preserve value; standardise representation where safe |
| D3 | Justified architectural difference | Isolate, document and test |
| D4 | Unnecessary implementation divergence | Propose common implementation |
| D5 | Defective implementation | Trace root cause and engineer a permanent correction |

No difference is to be classified as defective solely because it differs from the reference. Each finding requires source evidence and an explanation of its operational or consensus impact.

## 7. Reconciliation workstreams

The initial reconciliation is read-only and must compare the reference Rockets with their downstream clients.

### Workstream A — Repository and source baselines
- Record the exact Beta branch, commit SHA and source baseline for each repository.
- Identify shared modules, imported code, forks, cherry-picks and coin-specific modifications.
- Establish whether each downstream client actually derives from the expected reference implementation.
- Record uncommitted or unmerged differences only where the available source evidence supports doing so.

### Workstream B — Consensus and historical compatibility
- Compare block validation, transaction validation, difficulty adjustment, reward calculation and activation logic.
- Identify historical exceptions and transition boundaries.
- Verify that common code does not silently alter established chain rules.
- Record all consensus-sensitive differences as D1, D2 or D3 unless evidence proves a defect.

### Workstream C — Mining and staking
- Compare RandomX integration, dataset/cache lifecycle, thread allocation, miner readiness, RPC paths and block submission.
- Examine stale-tip behaviour and safe network recovery.
- For hybrid coins, compare staking eligibility, coinstake construction, reward accounting, wallet selection and PoW/PoS interaction.
- Distinguish algorithmic differences from configuration and operational defects.

### Workstream D — Networking and synchronisation
- Compare peer discovery, connection management, headers and block synchronisation, mempool behaviour, timeouts and reconnection.
- Identify differences that could explain stalled or unreliable mainnet operation.
- Preserve network identity and historical compatibility.

### Workstream E — Storage and wallets
- Compare database engines, schemas, transaction indexing, UTXO handling, wallet ownership, migration and recovery.
- Preserve historical wallet records, balances, addresses and transaction identifiers.
- Treat migration adapters as explicit compatibility boundaries, not reasons to fork all wallet behaviour.

### Workstream F — Quantum Shield and security
- Compare Shield implementation, activation, protected transaction handling, wallet integration and failure behaviour.
- Preserve mandatory Quantum Shield production gates.
- Do not weaken security or bypass activation checks to make a test or deployment pass.

### Workstream G — Interfaces, builds and operations
- Compare RPC methods, GUI controls, platform builds, packaging, configuration, system services, logging and recovery procedures.
- Identify inconsistent behaviour that affects actual operation even when consensus code is equivalent.

## 8. Reconciliation deliverables

The initial campaign must produce:

1. A verified repository/branch/commit baseline register for all seven coins.
2. A subsystem comparison matrix for Aurzola against Denzuve, Numoneta and Duprezo.
3. A subsystem comparison matrix for Uminta against Asveru and Sestovi.
4. A cross-reference comparison of the common modular foundation between Aurzola and Uminta.
5. A D1–D5 divergence register, with source paths, relevant symbols and commit references.
6. A standardise/preserve/configure/isolate decision for each material difference.
7. A defect register linking observed Alpha failures to suspected components, evidence and reproduction status.
8. A proposed correction and propagation plan, identifying which fixes are common and which require coin-specific work.

The report must distinguish verified findings, hypotheses and items not yet investigated. No source-level finding should be invented or inferred from the strategy alone.

## 9. Permanent-fix engineering policy

The programme explicitly favours proper engineering corrections over superficial patches.

For each confirmed defect:

1. Reproduce the failure or establish a reliable operational evidence trail.
2. Identify the root cause in the responsible subsystem.
3. Determine whether the defect is common to a reference architecture or coin-specific.
4. Design the smallest correct engineering change that resolves the underlying cause.
5. Add regression coverage that would have detected the defect.
6. Review effects on historical consensus, wallet ownership, security and network compatibility.
7. Build and qualify the candidate before controlled mainnet deployment.
8. Observe actual operation, record results and repeat if further defects emerge.

A workaround may be used only as a clearly identified, controlled diagnostic or emergency measure. It must not be mistaken for the permanent correction.

## 10. Rocket launch and iteration model

The Beta Rocket cycle is:

**Reconcile → Diagnose → Engineer → Review → Build → Qualify → Ignite → Observe → Correct → Relaunch.**

Mainnet operation is a primary source of operational evidence. Deployments must nevertheless be controlled: consensus-sensitive changes, activation changes, wallet migrations and security changes require appropriate review and qualification before deployment. A launch must never bypass safeguards or put historical chain integrity or user funds at avoidable risk.

Each iteration must record:
- Candidate commit and build identity.
- Deployment target and network/chain identity.
- Starting and ending chain state.
- Observed behaviour and logs.
- Defect reproduction and correction references.
- Regression and qualification results.
- Rollback/recovery plan and outcome.

## 11. Propagation to the downstream fleet

When a correction is proven in a reference Rocket:

- Identify the exact shared component or implementation.
- Determine which downstream coins contain the same affected code.
- Port or merge the correction through the appropriate development process.
- Resolve coin-specific integration differences without changing protected consensus or monetary rules.
- Run the applicable shared regression tests.
- Run each coin's own historical, consensus, wallet and mainnet qualification.
- Record the result separately for each downstream Rocket.

A fix in Aurzola does not automatically prove Denzuve, Numoneta or Duprezo correct. A fix in Uminta does not automatically prove Asveru or Sestovi correct. The reference Rockets reduce duplicated engineering effort; they do not remove individual verification.

## 12. Governance and release boundaries

- Published Alpha tags and historical baselines remain immutable.
- This programme is documented and developed in the existing `development/beta` branches.
- Initial reconciliation is read-only; no source changes are authorised merely by creating this report.
- Private development and qualification evidence should be retained.
- Dot remains the independent controlling reviewer under the established governance process.
- The existing Golden Standard remains in force.
- Quantum Shield remains a mandatory production-release gate.
- No artificial release deadlines are introduced.
- Beta candidates are developed and released one coin at a time, based on evidence and readiness.

## 13. Definition of success

The programme succeeds when:

- Both reference Rockets operate reliably under real mainnet conditions.
- Common components behave consistently across their applicable clients.
- Confirmed defects have permanent, regression-tested corrections.
- Downstream coins inherit applicable corrections without losing their individual identities or histories.
- Mining and staking work as intended for each coin's consensus model.
- Wallet accounting, network recovery, restart behaviour and security remain sound.
- Sustained operational evidence supports progression beyond Beta.

The Golden Standard and all applicable security and consensus qualification requirements remain controlling. Any additional duration or performance thresholds must be explicitly agreed and measured rather than assumed.

## 14. Guiding principle

**Standardise the engineering. Preserve the individuality. Perfect the operation.**

Seven independent cryptocurrencies. Two reference Rockets. One common modular foundation.

We will not redesign established systems without evidence. We will reconcile the source, identify justified differences, correct demonstrated defects at their root, ignite the reference Rockets, observe real behaviour and propagate qualified improvements through the fleet.

**Alpha discovers the defects. Beta eliminates them through iterative engineering. Production demonstrates sustained reliability.**

---

*This document records the adopted engineering strategy and the scope of the reconciliation campaign. It is not itself a completed source-code audit, defect diagnosis or declaration that any Rocket has passed Beta qualification.*
