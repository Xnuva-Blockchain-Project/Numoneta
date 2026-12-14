# DPZE-005 — Modular localisation qualification
29 November 2026. Source preparation; all execution gates OPEN.

Authority: GS-MOD-001 and GSH modular localisation standard.
Shared Localisation candidate: 7478ea690916d90806e13589dde6fabd38abb0a2 (development/catalogue-reconciliation).
Runner: contrib/duprezo/qualify_localisation.py, initial commit 965c98602423f318ae74705a21112cc455b442e3.

## Isolated qualification
Use a clean local checkout of the exact module revision, an independently identified Qt 6 lrelease executable, and a new evidence directory outside both repositories. No download is performed by the runner. Supply a reviewed language-to-plural-count JSON mapping; absent counts intentionally block reuse of plural translations, not compilation. Review coverage and fallback counts, not just exit status.

Example (paths are operator-supplied):
```sh
python3 -B contrib/duprezo/qualify_localisation.py \
  --module /path/to/pinned/Localisation \
  --lrelease /path/to/qt6/lrelease \
  --plural-counts /path/to/reviewed-plural-counts.json \
  --output /path/to/new-evidence-directory
```

Native src/qt/locale/CMakeLists.txt uses ts_files.cmake and qt6_add_lrelease; Qt resources are included through bitcoin_locale.qrc. Preserve these files and normal GUI resource linkage. Review output is never installed or linked into a release candidate by the runner.

## Qualification register (all OPEN)
- LOC-DPZE-01 exact dependency provenance, licence and clean checkout verification.
- LOC-DPZE-02 complete native catalogue inventory, compare historical branding reference independently; retain current English source and all original catalogues.
- LOC-DPZE-03 module test execution, classify unsupported XML, duplicate keys, ambiguous printf/Qt syntax, placeholders, plural metadata, markup and accelerator semantics.
- LOC-DPZE-04 reviewed per-language plural counts and fallback coverage; compare native-only keys; no silent deletion or approval.
- LOC-DPZE-05 deterministic regeneration in two independent output directories, compare TS and QM hashes with exact Qt version.
- LOC-DPZE-06 review all lrelease warnings and errors; verify actual Qt translator lookup and unfinished fallback including numerus cases.
- LOC-DPZE-07 complete DPZE-006 branding, regenerate source keys, verify message context and grammar; preserve protocol identifiers.
- LOC-DPZE-08 only after independent approval integrate reviewed TS/QM resources into native build; run full GUI and registered regressions on exact candidate.

A successful review compilation alone is not a release gate PASS. The current template is inherited English, not the final Duprezo rebrand. No production resource replacement, network change or monetary change authorized.
