# DPZE-PROFUNDUS-007 — Unified native mining and offline qualification preparation

## Green predecessor
Checkpoint 2e1efde8966c7bee94558a8087272d0c9524cbe1. Native commonality and localisation correction runs 47110425467 and 47110425572 passed. The independently qualified central RandomX pin is 9140db3fa502c01dc7459729b582b2dc69ddb5da.

## Native adoption candidate
The isolated regtest miner now consumes the shared RandomX light-worker engine, using one cache and one VM per worker instead of one cache per worker. It retains native contextual seed derivation, independent proof verification, exact parent checks, readiness checks and mainnet denial. The existing network consensus validation implementation is untouched. Full-memory native adoption and live network qualification remain open.

The manifest is the source of truth for the engine pin. The same CMake target is shared by native mining and digest comparison tests, and reuses the verified native RandomX vendor target.

## Offline T620 preparation
The source qualification runner now takes seven clean immutable module checkouts and two vendor reference checkouts, builds all currently integrated candidate modules including GUI localisation and isolated Quantum Shield, records binary digests and registered test results, rejects skipped or failed suites, and checks source cleanliness. It requires an unprivileged user and isolated home/cache/temp paths. The runner has not yet been executed on the T620. No historical replay, real-network block acceptance, wallet accounting or sustained-operation evidence is claimed.

## Qualification
The new native integration must pass seven registered suites, including the frozen shared/native digest comparison, native CPU mining and mainnet denial. The runner's syntax/help is checked in CI. Previously qualified components are not being rewritten.

Production activation, complete artwork integration, remaining shared header modules, historical replay and Golden Standard release gates remain outstanding.
