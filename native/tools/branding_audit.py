#!/usr/bin/env python3
"""Report candidate foreign currency branding in native user-facing sources.
Read-only: findings need review; upstream attribution and protocol names remain.
"""
import pathlib
import re
import json

ROOT = pathlib.Path(__file__).resolve().parents[1]
PATTERN = re.compile(r"\b(?:Uminta|UMTA|Aurzola|AUZV|Duprezo|Denzuve|Asveru|Sestovi)\b|\b(?:xnuva|bitcoin):|\bXnuva(?: Core|[- ]Qt| address(?:es)?| network)\b|\bBitcoin(?: Core| address(?:es)?| network)\b", re.I)
EXTENSIONS = {".cpp", ".h", ".ui", ".ts", ".rc", ".in", ".qrc", ".cmake", ".desktop"}
findings = []
for base in (ROOT / "src/qt", ROOT / "share", ROOT / "cmake"):
    for path in sorted(base.rglob("*")):
        if not path.is_file() or path.suffix not in EXTENSIONS:
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            if "copyright" in line.lower() or not PATTERN.search(line):
                continue
            findings.append({"path":str(path.relative_to(ROOT)), "line":number,
                             "category":"catalogue" if path.suffix==".ts" else "source",
                             "text":line.strip()})
print(json.dumps({"candidate_count":len(findings),"findings":findings},ensure_ascii=False,indent=2))
