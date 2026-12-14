# Duprezo Transition Release 1 — GitHub preparation handover
29 November 2026. Runtime qualification remains OPEN.

## Baselines
Development branch: modernisation/duprezo-transition-release-1.
Original baseline: a055ca1d9d128aaa6809e470514a181354b6c848.
Historical refs: reference/xnuva/*.
Shared RandomX candidate: 97fbbed78b24f089cafb20c89d5fd42579077b4b.
Localisation candidate: 7478ea690916d90806e13589dde6fabd38abb0a2.
GitHub comparison at 6148ff8b89e8cf2ce81dbe2c8e04e26165ba89bb: 30 ahead, zero behind, 25 changed/added paths; no inherited consensus or wallet implementation change reported. Repeat comparison on final candidate.

## Execution sequence
1. Preserve original binaries, immutable chain/wallet backups, source and historical refs. Do not interrupt Aurzola or use live data directories.
2. Integrate approved locally saved duprezo-splash-master.png and matching icon derivatives; record checksums. Keep dynamic startup panel and network differentiation. Packaging and translated branding remain incomplete.
3. Run python3 -B -m unittest discover -s contrib/duprezo -p test_qualification_evidence.py.
4. Run qualify_source.py --help and supply exact reviewed candidate commit, clean pinned shared engine, Xnuva and upstream RandomX reference repositories, external new evidence directory, suitable parallelism. Linux, Python 3.11+, Qt6, CMake/CTest with JUnit output and build dependencies required. No missing/skipped test accepted automatically. Investigate all failures before proceeding.
5. Run qualify_localisation.py --help with clean pinned module, Qt6 lrelease, independently reviewed plural counts and new evidence directory. Review output; do not replace native resources automatically.
6. Independently replay the same fixed-tip chain snapshot with original and candidate binaries, networking disabled, assumevalid disabled, no inherited candidate chainstate. Compare exports using reconcile_chain.py. See DPZE-007-RUNTIME-QUALIFICATION.md.
7. Compare normalized wallet and treasury evidence with reconcile_accounting.py. Verify collection completeness and provenance independently. Never publish private wallet evidence.
8. Finish outstanding source/branch audit, DPZE-003 functional repairs, shared RandomX production adoption and its independent qualification; prepare final packaging. Shared RandomX is currently test-only.
9. Require real-network acceptance, wallet credit, treasury/explorer checks, restart/recovery, 24–48h sustained operation and explicit release approval.

## Accounting input contract
Both inputs: tip (64 lowercase hex), height (integer >=88). Wallet: balances.mine and balances.watchonly, each with trusted, untrusted_pending, immature coin amounts. Record absent watch-only balances as zero only after verification. outputs: txid,vout,amount,spendable,solvable,locked,safe,confirmations,scriptPubKey. transactions: unique txid,confirmations,blockhash (null if unconfirmed), details_digest (independently canonicalized transaction details SHA-256). ownership: scriptPubKey,ismine,iswatchonly. Treasury: rewards rows txid,vout,blockhash,height,amount,recipient_script,state (immature/mature/orphaned). Maturity check uses confirmations >=100; independently test spendability and chain membership. Normalize equivalent state and identical tip. Comparator MATCH is not proof of completeness or independent collection. Do not compare fabricated or empty evidence as a release gate. CLI: python3 -B contrib/duprezo/reconcile_accounting.py wallet ORIGINAL.json CANDIDATE.json --output NEW_REPORT.json (or treasury mode).

## Stop boundary
No runtime PASS claimed. All new scripts and C++ changes require execution. Resource-failure injection, full-memory parity, historical source audit, production adapter adoption, artwork integration, packaging, data replay and runtime qualification remain open. Avoid adding speculative changes before the first consolidated test batch. No mainnet activation, live wallet modification or production deployment authorized.
