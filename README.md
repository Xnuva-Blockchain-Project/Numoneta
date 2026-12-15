> [!IMPORTANT]
> **Current software:** Use the [Christmas Alpha v0.1.0-alpha](https://github.com/Xnuva-Blockchain-Project/Numoneta/releases/tag/v0.1.0-alpha) for downloads and the [main branch](https://github.com/Xnuva-Blockchain-Project/Numoneta/tree/main) for maintained source. Earlier release tags and superseded development branches are historical engineering checkpoints only, not supported versions for new installation or mining.

> [!IMPORTANT]
> **XNUVA Blockchain Project — Resumption of Currency Modernisation (8 December 2026)**
>
> Following the successful establishment of the [Uminta](https://github.com/Xnuva-Blockchain-Project/Uminta) mainnet and significant advances in the Profundus engineering architecture, the XNUVA Blockchain Project has decided to resume the independent modernisation programmes of its six existing cryptocurrencies: Aurzola, Denzuve, Duprezo, Asveru, Sestovi and Numoneta. This decision supersedes the development freeze announced on 6 December 2026.
>
> **A common technological foundation.** Uminta represents an important milestone in the development of our blockchain technology, bringing together native RandomX CPU mining, integrated Proof of Stake, Quantum Shield and a modular engineering architecture. The experience and technology gained through Uminta will provide a reference foundation for the continued modernisation of our six existing currencies, subject to their individual consensus, historical and monetary requirements.
>
> **Preservation and continuity.** Each currency will retain its independent identity, blockchain history, ownership and established monetary policies. Previously agreed modernisation objectives will resume from their preserved development checkpoints. Existing engineering work and qualification evidence will be retained. Development will proceed methodically, one currency at a time after completion of Uminta, with independent technical review and rigorous [Golden Standard qualification](https://github.com/Xnuva-Blockchain-Project/Golden-Standard-Modernisation). Reliability, security and long-term sustainability will take precedence over release deadlines.
>
> **Voluntary migration and historical restitution.** Uminta will continue to serve as a planned permanent voluntary inbound migration option for holders of the six currencies. Holders who prefer not to await the completion of their currency's modernisation will be able to request migration once the applicable swap mechanisms have been qualified and activated, subject to verified deposits and entitlements, reserve availability and reconciliation. Existing historical restitution commitments, particularly those associated with Numoneta, remain preserved. Appropriate reconciliation safeguards will prevent duplicate claims or compensation. Migration will remain entirely voluntary; no holder will be required to surrender or convert their existing cryptocurrency.
>
> **Development status.** All six currency modernisation programmes are restored to development status. This announcement does not constitute a production software release, activation of new consensus rules or commencement of live currency swaps. No conversion rates, guaranteed redemption or release dates are being announced.
>
> **No action is presently required from holders. Do not send coins, wallet files, private keys or recovery phrases in anticipation of a swap.** Any future migration procedure will be announced separately through official project channels after qualification.
>
> The XNUVA Blockchain Project remains committed to preserving its blockchain heritage while developing secure, independent and sustainable cryptocurrency technology.
>
> **Seven currencies. One technological foundation. A shared commitment to engineering excellence.**
>
> *XNUVA Blockchain Project*

# Numoneta (NUMT) — Profundus foundation

**Status (14 December 2026): historical mainnet revived; experimental public alpha preparation. No production release or public alpha publication has yet been authorised.**

The adopted historical tip at height 175,168 was extended by the first RandomX mainnet block at height 175,169 on 14 December 2026. Both the wallet node and public peer accepted the same block and preserved it through the corrective restart. The public node runs a permanent service with inbound P2P and private RPC. Quantum Shield is active on mainnet; protected receiving and spending are enabled, but a confirmed protected payment has not yet been demonstrated.

- Accepted application source: [`5f8d185b33bfabe73dc170626d0c320155685c1d`](https://github.com/Xnuva-Blockchain-Project/Numoneta/commit/5f8d185b33bfabe73dc170626d0c320155685c1d).
- [Ubuntu corrective qualification](https://github.com/Xnuva-Blockchain-Project/Numoneta/actions/runs/49314720090): 311/311 native assertions across 14 selected cases, two fuzz translation units compiled, four executable version smoke checks passed. Earlier Windows and macOS evidence belongs to the previous candidate; exact-candidate packages remain pending.
- Revival block: `44357fbb92160f97a1afb4dae97b4085f2e6e4a64d7a83917ec1310d0e97e2c8`. Actual coinbase: 3.93682978 NUMT miner, 0.20720156 NUMT development, zero restitution.
- Alpha scope: matching inherited module evidence is credited; differing RandomX and Wallet-GUI revisions retain Numoneta-specific evidence. Confirmed protected payments, mature one-shot native staking (not automatic staking), and sustained mining remain alpha-phase operational demonstrations. Restitution remains disabled.
- Alpha packages will be tied to the accepted application source, not this documentation-only reconciliation. Full production qualification remains separate.

**Experimental software:** do not use for significant funds, merchant applications or production reliance. Back up wallets securely and never disclose private keys, passphrases or recovery phrases.

This repository consolidates the sixth independent XNUVA Blockchain Project currency proposal in [issue #5](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/issues/5). It imports the planning foundation from the [AMLToken-Revival development branch](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/tree/modernisation/numoneta-transition-release-1), based on historical evidence commit `0156ba0e239a516471298b5cf8bb1eb055919f12`. AMLToken-Revival remains the historical preservation and evidence repository; Numoneta is the independent future engineering repository, not a new chain or token.

## Identity
- Numoneta (NUMT), Numoneta Core; antique bronze; smallest denomination Princep.
- Derived from Roman monetary terms nummus and moneta. Eight letters are a deliberate exception to the seven-letter naming preference.
- Formal trademark, ticker and domain clearance remains outstanding.

## Immutable historical evidence
Same genesis, same authenticated historical ledger, same ownership. Preserve original serialized blocks, addresses and keys; do not recreate balances or mine replacement history. The authenticated recovered snapshot at height 175168 is the adopted revival tip for Profundus, not a claim that it was the final historical block. Later authenticated evidence may establish restitution eligibility but cannot automatically replace the adopted ledger. See [chain identity](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/CHAIN_IDENTITY.md), [evidence register](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/EVIDENCE_REGISTER.md), [historical recovery](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/HISTORICAL_CHAIN_RECOVERY.md) and [independent reproduction](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/INDEPENDENT_REPRODUCTION.md).

Historical PoW is SHA256d, not RandomX. Historical monetary limits and subsidy rules must remain valid at historical heights. No confiscation, additional premine or preferential allocation. The original authorised-peer control is not a feature of the decentralised revival. See [network policy](https://github.com/Xnuva-Blockchain-Project/AMLToken-Revival/blob/0156ba0e239a516471298b5cf8bb1eb055919f12/docs/NETWORK_REVIVAL_POLICY.md).

## Agreed Profundus monetary policy
The approved Profundus monetary policy is a 555,000,000 NUMT absolute lifetime issuance cap, including a 255,000,000 NUMT Historical Restitution Reserve (HRR). The ordinary issuance ceiling is 300,000,000 NUMT, including all historical issuance. The original block-1 allocation was 145,000,000; the operator-supplied NUMT-AUDIT-01 UTXO reconciliation supports historical ordinary issuance of 145,000,000.17516700 NUMT and remaining ordinary issuance headroom of 154,999,999.82483300 NUMT, excluding the unspendable genesis output. Historical audit evidence is retained; full production qualification remains distinct from the independently accepted experimental alpha scope.

The HRR is an indefinite, unissued conditional allowance, not a premine, wallet balance, treasury asset or circulating supply. Zero reserve coins are created at launch. Only proven, uncompensated claims may activate the precise amount owed:
- **HRR-A:** authenticated AMLToken history beyond the adopted tip at height 175168.
- **HRR-B:** authenticated AMLToken-to-AML Bitcoin swap/migration entitlement, subject to proof of actual surrender or conversion, ownership or entitlement, and absence of duplicate recovery. A promised swap or loss of market value alone does not qualify.

Unused allowance never enters circulation, never expires or reverts to mining or treasury, is never replenished and cannot be reassigned. If no claim succeeds, maximum eventual issuance is 300,000,000 NUMT; partial claims increase that ceiling only by the amount actually issued, up to 555,000,000. Actual issuance may be lower. No additional developer premine. Publish actual cumulative ordinary issuance, actual restitution issuance and remaining conditional allowance separately from circulating supply. No price or liquidity is promised.

The ordinary ceiling and conditional restitution policy are implemented in the revival candidate; restitution activation remains disabled. Evidence/provenance, eligibility, migration verification, unified entitlement registry and cross-category deduplication, oversubscription and activation require reconciliation and qualification before any restitution issuance.

See the [Numoneta Historical Restitution module](https://github.com/Xnuva-Blockchain-Project/Numoneta-Historical-Restitution). Earlier research manifests and offline models are historical research, not the adopted monetary policy or consensus code. The adopted forward parameters are implemented in the accepted application source; the first revival coinbase is reconciled above.

## Selective Proof-of-Stake and development funding

Implemented forward design: RandomX CPU proof of work is active from the revival boundary; the hybrid PoW/PoS architecture uses the shared [Proof-of-Stake engine](https://github.com/Xnuva-Blockchain-Project/Xnuva-Proof-of-Stake-Engine). Historical coins, restitution issuance and development subsidy outputs have zero staking eligibility. New public RandomX subsidies and subsequent qualified public PoS subsidies may carry staking eligibility; transfers preserve eligible value without converting ineligible value. All units remain transferable at equal face value. No claim is made that the market will value both equally.

Allocate 5% of newly issued ordinary PoW and PoS subsidies to development, within the existing ordinary ceiling; the public producer receives the remainder. Do not apply this to historical issuance, fees or restitution. The first mainnet development allocation has been reconciled against the actual coinbase. Further treasury governance remains subject to the project's approved policy. Do not introduce a second mandatory development levy.

See [selective staking design](docs/SELECTIVE_STAKING.md) and [historical supply audit](docs/NUMT-AUDIT-01.md). Native protected staking is available through the one-shot RPC; mature stake acceptance has not yet been demonstrated on Numoneta mainnet. No automatic staking or production release is claimed.

## Historical development sequence and production qualification
1. **NUMT-001:** locate exact clean reconstructed source and historical block artifact on project machines; record SHA-256, Git state, licence/attribution, build instructions and evidence provenance. Preserve originals read-only. Compare existing reconstruction branch against main without overwriting documentation.
2. **NUMT-002:** publish permitted reproducibility artifacts, verify genesis/tip and complete independent full replay. Investigate candidate later history, without assuming length proves authenticity.
3. **NUMT-003:** audit original subsidy, block-1 allocation, all issuance paths, UTXO supply and historical wallet compatibility; distinguish issued, unspent, burned and unknown balances. Preserve the historical consensus implementation.
4. **NUMT-004:** establish modern C++ core baseline on separate experimental source history; integrate pinned shared RandomX, mining, localisation, wallet, testing and packaging components only after compatibility review. Retain project ownership of roadmap and selectively port upstream security fixes with tests.
5. **NUMT-005:** specify candidate monetary and RandomX rules, activation and legacy-peer compatibility, exact integer rounding, overflow protection, reorgs and cumulative cap enforcement; public review and explicit approval required before production activation.
6. **NUMT-006:** isolated functional qualification, then rebrand and requalify; preserve upstream history/licences and historical wallet/address compatibility. Princep presentation must not change historical base units.
7. **NUMT-007:** Golden Standard release gates: historical replay, independent P2P acceptance, wallet credit/accounting, spend/restart/restore, mining regression, adverse conditions, cross-machine qualification, treasury integration if applicable and 24–48h sustained operation. Release only with recorded evidence and explicit approval.

All six legacy ledgers remain independent; consolidate engineering maintenance through modularisation. The sequence above records the original engineering programme and full production qualification objectives, not additional experimental alpha gates.

## Local offline checks
From this directory run `python3 -m unittest -v test_supply_model.py`. No node, wallet, network or consensus code is touched.

The historical evidence repository remains the provenance record for the original ledger and reconstruction artifacts; the modern native application source is in this repository. See the [Golden Standard Handbook](https://github.com/Xnuva-Blockchain-Project/Golden-Standard-Modernisation).

## Licensing and attribution

New project-owned foundation code is released under the repository's MIT licence. Preserve inherited copyright notices and applicable licences when importing Bitcoin Core and other components. The exact original AMLToken-specific licence is unverified; do not publish uncertain third-party code without review.
