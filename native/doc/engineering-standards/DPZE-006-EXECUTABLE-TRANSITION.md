# DPZE-006 C2 — Executable transition
29 November 2026. Source preparation only; no release qualification.

The CMake option DUPREZO_EXPERIMENTAL_BINARY_NAMES defaults OFF. The duprezo-qt-review configure preset enables it in a separate build directory with unit and GUI tests. Internal CMake targets remain inherited; default runtime filenames retain xnuva compatibility. No binary aliases or automatic installation into existing systems are provided.

## Protected identities
Keep QAPP_ORG_NAME, QAPP_APP_NAME_* and QAPP_ORG_DOMAIN unchanged to preserve existing network-specific Qt settings. Keep xnuva data directory/config, xnuva: URI and IPC prefix, peer user agent, HRP, message signing and consensus unchanged. Avoid concurrent legacy and candidate processes sharing a wallet or data directory.

## Packaging qualification gates — OPEN
1. Configure both naming modes and verify enabled output targets, including platform extensions.
2. Audit launcher dispatch, RPC CLI discovery, miner.sh, treasury/explorer scripts, functional test framework and deployment service units for hard-coded executable paths.
3. Audit installed manpages (currently inherited target names), desktop files, icons, Windows resources, macOS bundle, packaging scripts and release checksums. Do not ship a renamed candidate package with inconsistent metadata.
4. Run --version and --help for every enabled executable. Verify launcher and IPC dispatch, explicit isolated datadir, wallet loading, RPC and shutdown/restart.
5. Verify legacy Qt settings and stored display-unit IDs, including all supported networks.
6. Integrate approved duprezo-splash-master.png and matching icons in a later graphical batch. Record provenance and SHA-256. Artwork not yet committed.
7. Run independent regression and historical continuity checks before enabling names by default.

Example configure command (not executed): cmake --preset duprezo-qt-review
Build candidate using the inherited target names. Never deploy over running infrastructure. Existing production naming remains authoritative until qualified.
