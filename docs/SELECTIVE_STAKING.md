# Selective Proof-of-Stake — Profundus design requirements

Status: approved engineering direction, not an active or qualified consensus protocol.

## Policy
RandomX is the initial security mechanism. A later hybrid activation must be separately reviewed and qualified. The shared Xnuva-Proof-of-Stake-Engine supplies common primitives; Numoneta-specific eligibility rules remain in a coin adapter. No changes to other currencies' staking rules.

Only new public RandomX subsidy value and subsequent qualified public staking subsidy value may originate staking eligibility. All pre-revival UTXOs, HRR-A/HRR-B restitution outputs and the 5% development subsidy allocation originate zero eligible value. Historical holders may acquire eligible coins by ordinary transfer. Staking rights are properties of eligible amounts, not addresses or account identity.

## Consensus design
Represent eligible amount E for each spendable output of value V, with 0 <= E <= V in atomic units. The historical boundary initializes E=0. In ordinary transactions, total eligible output value cannot exceed eligible input value; ineligible value cannot acquire eligibility. A deterministic, canonical allocation rule covering mixed inputs, change, output ordering and fees must be selected before implementation. Eligibility must not be reset by transfers, address changes, splitting, merging, script changes, wallet import, or chainstate rebuilding. Fees cannot create fresh eligible value through coinbase recycling; specify treatment of eligible fee value and enforce conservation across producer and development outputs. Stake principal preserves its existing eligibility; only authorized new public subsidy may increase it. Prevent duplicate stake use and handle maturity, unbonding/locking if adopted, reorgs, undo, and deterministic chainstate commitments.

A 5% development share is deducted from each new ordinary PoW or PoS subsidy, never from historical holdings, restitution or fees. Exact integer rounding and the transparent recipient policy are pending. No duplicate mandatory development levy. All subsidy issuance shares the ordinary ceiling of 300,000,000 NUMT, including historical issuance. The separate 255,000,000 HRR allowance is excluded from staking and ordinary issuance. Absolute cap 555,000,000 NUMT. No new premine, no tail emission.

## Qualification gates
- Compare original historical replay and wallet balances, with zero historical eligible amount.
- Prove eligible-value conservation under mixed transactions, fees, splits, merges, burns, reward rounding, and malformed inputs.
- Reject legacy, restitution and development output laundering, double staking and unauthorized subsidy.
- Verify independent nodes agree on chainstate, stake weight, reorg/undo and restart/reindex.
- Model concentration, miner/staker participation, stake grinding, long-range attacks, nothing-at-stake, chain selection and hybrid liveness. PoW must not be bypassed by an unqualified PoS chain-selection rule.
- Expose eligible and ineligible balances clearly in wallet/RPC and explorer, including mixed transactions. All units have identical nominal value but different staking rights may affect market fungibility.
- Establish minimum eligible distribution, activation parameters, emission schedule and explicit production approval before enabling staking.

Unresolved: deterministic eligibility allocation and fee handling, exact hybrid consensus and finality, staking maturity, activation conditions, reward split and developer recipient governance. No executable consensus implementation is claimed.


### Mining reward attribution (NUMT-F03B)

For a partial coinbase claim, the mandatory scheduled development output is reserved first and has zero eligibility. Claimed public outputs consume available transaction fees first, in serialized output order excluding that development output. Only the remaining actual public subsidy is newly eligible. Unspendable outputs do not enter the UTXO set. Unclaimed subsidy does not replenish scheduled issuance. Normal connection and crash rollforward use the same allocation; fees are reconstructed from native undo during recovery. Mainnet and PoS activation remain gated; qualification is required.

### Actual mining claim accounting (NUMT-F03D)

The native per-block accounting primitive uses the same fees-first allocation as block connection. It separately reports public subsidy actually claimed, mandatory development subsidy, fees claimed, unclaimed subsidy and newly eligible spendable value. Claimed subsidy assigned to an unspendable output counts as claimed issuance but not spendable stake weight. This distinction prevents UTXO balances being confused with issuance. Tests cover partial claims, burns, rounding to zero under the staged rounding convention, exhausted subsidy, fee-only blocks and excessive claims. This does not approve the staged rounding policy, establish persistent cumulative accounting, or enable forward consensus. Persistent branch-aware ordinary issuance and restitution accounting remain separate integration gates.
