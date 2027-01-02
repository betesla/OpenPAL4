"""Locate supported PAL4 installations using platform registration metadata only."""

import json
import os
from pathlib import Path

try:
    import winreg
except ImportError:
    winreg = None

_LIMIT = 4 * 1024 * 1024
_UNINSTALL = r"Software\Microsoft\Windows\CurrentVersion\Uninstall"


def _read(path, encodings=("utf-8-sig",)):
    try:
        with path.open("rb") as stream:
            data = stream.read(_LIMIT + 1)
        if not data or len(data) > _LIMIT or b"\0" in data:
            return ""
        for encoding in encodings:
            try:
                return data.decode(encoding)
            except UnicodeDecodeError:
                pass
    except OSError:
        pass
    return ""


def _valve_pairs(path):
    text = _read(path)
    key = None
    i = 0
    while i < len(text):
        c = text[i]
        i += 1
        if c in "{}":
            key = None
        elif c == "/" and i < len(text) and text[i] == "/":
            end = text.find("\n", i)
            i = len(text) if end < 0 else end + 1
        elif c == '"':
            value = []
            while i < len(text) and text[i] != '"':
                if text[i] == "\\" and i + 1 < len(text) and text[i + 1] in '\\"':
                    i += 1
                value.append(text[i])
                i += 1
            if i == len(text):
                break
            i += 1
            value = "".join(value)
            if key is None:
                key = value
            else:
                yield key, value
                key = None


def _root(value):
    if not isinstance(value, str) or not value or "\0" in value:
        return None
    value = os.path.expandvars(value.strip().strip('"'))
    path = Path(value)
    return path if path.is_absolute() else None


def _registry_text(key, name):
    try:
        value, kind = winreg.QueryValueEx(key, name)
        if kind in (winreg.REG_SZ, winreg.REG_EXPAND_SZ) and isinstance(value, str):
            return value
    except OSError:
        pass
    return ""


def _uninstall_roots(uninstall, cube, wegame):
    index = 0
    while True:
        try:
            name = winreg.EnumKey(uninstall, index)
        except OSError:
            break
        index += 1
        try:
            with winreg.OpenKey(uninstall, name) as key:
                names = (name, _registry_text(key, "DisplayName"))
                if any(n.startswith("方块游戏平台") for n in names):
                    cube.append(_registry_text(key, "InstallLocation"))
                elif "仙剑奇侠传四 配音版" in names:
                    wegame.extend(_registry_text(key, field) for field in ("InstallSource", "InstallLocation"))
        except OSError:
            continue


def _registry_roots():
    steam, cube, wegame = [], [], []
    for hive in (winreg.HKEY_CURRENT_USER, winreg.HKEY_LOCAL_MACHINE):
        for view in (winreg.KEY_WOW64_32KEY, winreg.KEY_WOW64_64KEY):
            access = winreg.KEY_READ | view
            try:
                with winreg.OpenKey(hive, r"Software\Valve\Steam", 0, access) as key:
                    steam.extend(_registry_text(key, field) for field in ("SteamPath", "InstallPath"))
            except OSError:
                pass
            try:
                with winreg.OpenKey(hive, _UNINSTALL, 0, access) as uninstall:
                    _uninstall_roots(uninstall, cube, wegame)
            except OSError:
                pass

    def unique_paths(values):
        return list(dict.fromkeys(path for value in values if (path := _root(value)) is not None))

    return unique_paths(steam), unique_paths(cube), unique_paths(wegame)


def _detect_from_roots(steam_clients, cube_clients, wegame_installs):
    games = []
    seen = set()

    def add(platform, path):
        try:
            if not (path / "gamedata").is_dir():
                return
            path = path.resolve()
            identity = os.path.normcase(str(path))
            if identity not in seen:
                seen.add(identity)
                games.append((platform, path))
        except (OSError, ValueError):
            pass

    libraries = list(steam_clients)
    for client in steam_clients:
        for key, value in _valve_pairs(client / "steamapps" / "libraryfolders.vdf"):
            if key == "path" or (key and key.isascii() and key.isdigit()):
                path = _root(value)
                if path is not None:
                    libraries.append(path)
    for library in dict.fromkeys(libraries):
        apps = library / "steamapps"
        values = dict(_valve_pairs(apps / "appmanifest_681820.acf"))
        folder = values.get("installdir", "")
        if (values.get("appid") == "681820" and folder not in ("", ".", "..")
                and "/" not in folder and "\\" not in folder and ":" not in folder):
            add("Steam", apps / "common" / folder)
    for client in cube_clients:
        apps = client / "games" / "apps"
        try:
            doc = json.loads(_read(apps / "app_1000001.manifest", ("utf-8-sig", "gbk")))
            if isinstance(doc, dict) and doc.get("appid") in (1000001, "1000001"):
                add("方块游戏", apps / "1000001")
        except (ValueError, TypeError, RecursionError):
            pass
    for install in wegame_installs:
        add("WeGame", install)
    return games


def detect_games() -> list[tuple[str, Path]]:
    """Return registered game roots with a gamedata directory, without disk scans."""
    if winreg is None:
        return []
    return _detect_from_roots(*_registry_roots())
