# DPZE-PROFUNDUS-006 — Targeted native corrections

Reference qualification checkpoint: `41a20de207f265be925f1d021b4e43544c6ed784`.

## Mining readiness
Native build completed and five of six registered suites passed. The isolated CPU-mining suite was denied at the connected genesis. The inherited ConnectBlock genesis branch sets the coins-view best-block marker but does not perform script validation of its unspendable coinbase. The adapter now recognises only the exact configured regtest genesis, height zero, no parent, native transaction validity and matching coins-view best block. Loading, interruption, best-header, exact parent and non-regtest rejection remain unchanged; subsequent blocks require script validity. A fixture checks the loading denial and readiness restoration. No consensus or live-network change is made.

## Localisation
The pinned shared module requires each of its 25 reviewed source mappings to match the application source inventory. The previous native English inventory and GUI sources contained inherited Bitcoin and older Xnuva spellings. All 25 mapped strings have been aligned in the actual native sources and English inventory. Changed English translations are marked unfinished, leaving the source as fallback. No shared-module integrity check is relaxed; the legacy payment URI, network identifiers and monetary policy are retained. The targeted GUI qualification now builds the GUI library as well as generating the localisation resource.

## Evidence and gates
- Shared RandomX qualification: run 47100216454, PASS.
- Shared module qualification: run 47103602027, PASS.
- Foundation: run 47103601930, PASS.
- Isolated Quantum Shield validation and recovery: run 47103602118, PASS; not production activation.
- Targeted native mining and localisation corrections require new green results.
- General CI and eventual T620 release qualification remain separate gates.
