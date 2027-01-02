# -*- coding: utf-8 -*-
"""Offline validator for OpenPAL4 five-locale catalogs, codegen, and optional shared Crowdin sync."""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LOCALES = ("zh-CN", "zh-TW", "en-US", "ja-JP", "it-IT")
PLACEHOLDER_RE = re.compile(r"\{[0-9]+\}|%[sdif]")
FLAT_KEY_RE = re.compile(r"^[a-z0-9_]+(\.[a-z0-9_]+)*$")
DEFAULT_SHARED_CROWDIN = ROOT.parent / "pal4-multilang-localization"


def check_group(name: str, files: dict[str, Path]) -> int:
    tables: dict[str, dict[str, str]] = {}
    for loc in LOCALES:
        p = files[loc]
        if not p.is_file():
            raise SystemExit(f"[FAIL] {name}: missing {p}")
        raw = p.read_bytes()
        if raw.startswith(b"\xef\xbb\xbf"):
            raise SystemExit(f"[FAIL] {name}: unexpected UTF-8 BOM in {p}")
        data = json.loads(raw.decode("utf-8"))
        if not isinstance(data, dict) or not data:
            raise SystemExit(f"[FAIL] {name}: empty or non-object JSON in {p}")
        for k, v in data.items():
            if not isinstance(k, str) or not FLAT_KEY_RE.fullmatch(k):
                raise SystemExit(f"[FAIL] {name}: invalid flat dot-key {k!r} in {p}")
            if not isinstance(v, str) or not v:
                raise SystemExit(f"[FAIL] {name}: empty value for {k!r} in {p}")
        tables[loc] = data

    base_keys = set(tables["zh-CN"].keys())
    for loc in LOCALES[1:]:
        cur = set(tables[loc].keys())
        if cur != base_keys:
            raise SystemExit(
                f"[FAIL] {name} ({loc}): key mismatch missing={sorted(base_keys - cur)[:5]} extra={sorted(cur - base_keys)[:5]}"
            )
    for k in sorted(base_keys):
        base_ph = sorted(PLACEHOLDER_RE.findall(tables["zh-CN"][k]))
        for loc in LOCALES[1:]:
            cur_ph = sorted(PLACEHOLDER_RE.findall(tables[loc][k]))
            if cur_ph != base_ph:
                raise SystemExit(
                    f"[FAIL] {name} ({loc}) {k}: placeholder mismatch {base_ph} vs {cur_ph}"
                )
    print(f"[PASS] {name}: {len(base_keys)} keys x {len(LOCALES)} locales")
    return len(base_keys)


def check_codegen() -> None:
    for script in ("launcher/ui/generate.py", "tools/i18n/generate_game_i18n.py"):
        proc = subprocess.run([sys.executable, "-B", str(ROOT / script), "--check"], cwd=ROOT)
        if proc.returncode != 0:
            raise SystemExit(f"[FAIL] codegen outdated: {script}")
        print(f"[PASS] {script} --check")


def check_shared_crowdin() -> None:
    env_repo = os.environ.get("PAL4_CROWDIN_REPO")
    repo = Path(env_repo) if env_repo else DEFAULT_SHARED_CROWDIN
    sync_script = repo / "tools" / "sync_openpal4.py"
    if not sync_script.is_file():
        print(f"[SKIP] shared Crowdin repo not found at {repo}")
        return
    proc = subprocess.run(
        [sys.executable, "-B", str(sync_script), "--check", "--openpal4-root", str(ROOT)],
        cwd=repo,
    )
    if proc.returncode != 0:
        raise SystemExit(f"[FAIL] shared Crowdin sync check failed against {repo}")


def main() -> None:
    total = 0
    total += check_group("launcher/i18n", {loc: ROOT / f"launcher/i18n/{loc}.json" for loc in LOCALES})
    total += check_group("assets/i18n", {loc: ROOT / f"assets/i18n/{loc}/ui.json" for loc in LOCALES})
    total += check_group("tools/i18n", {loc: ROOT / f"tools/i18n/{loc}.json" for loc in LOCALES})
    check_codegen()
    check_shared_crowdin()
    print(f"\nALL I18N CHECKS PASSED ({total} keys x {len(LOCALES)} locales = {total * len(LOCALES)} strings)")


if __name__ == "__main__":
    main()
