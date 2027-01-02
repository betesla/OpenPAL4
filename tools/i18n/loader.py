# -*- coding: utf-8 -*-
"""Lightweight loader for OpenPAL4 Python companion tools (tools/i18n/*.json)."""
from __future__ import annotations

import json
import os
from pathlib import Path

I18N_DIR = Path(__file__).resolve().parent
LOCALES = ("zh-CN", "zh-TW", "en-US", "ja-JP", "it-IT")
LOCALE_NAMES = ("简体中文", "繁體中文", "English", "日本語", "Italiano")

_CACHE: dict[str, dict[str, str]] = {}
_ACTIVE = "zh-CN"


def parse_locale(code: str | None) -> str:
    if not code:
        return "zh-CN"
    c = str(code).replace("_", "-").lower()
    if c.startswith(("zh-tw", "zh-hant", "zh-hk", "zh-mo")):
        return "zh-TW"
    if c.startswith("en"):
        return "en-US"
    if c.startswith("ja"):
        return "ja-JP"
    if c.startswith("it"):
        return "it-IT"
    return "zh-CN"


def _load(locale: str) -> dict[str, str]:
    if locale not in _CACHE:
        path = I18N_DIR / f"{locale}.json"
        _CACHE[locale] = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
    return _CACHE[locale]


def set_active_locale(code: str | None) -> str:
    global _ACTIVE
    _ACTIVE = parse_locale(code)
    return _ACTIVE


def active_locale() -> str:
    return _ACTIVE


def tr(key: str, locale: str | None = None) -> str:
    loc = parse_locale(locale) if locale else _ACTIVE
    val = _load(loc).get(key)
    if val:
        return val
    return _load("zh-CN").get(key, key)


def trf(key: str, *args: object, locale: str | None = None) -> str:
    text = tr(key, locale=locale)
    for i, arg in enumerate(args):
        text = text.replace("{" + str(i) + "}", "" if arg is None else str(arg))
    return text


set_active_locale(os.environ.get("PAL4_LANG", "zh-CN"))
