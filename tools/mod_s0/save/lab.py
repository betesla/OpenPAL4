"""S0.4 standalone experiment. Never opens or modifies game save slots."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile
import uuid
import zipfile
import re

SAFE = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,79}\Z")


def safe_name(name):
    stem = name.split(".")[0].upper()
    reserved = {"CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1, 10)),
                *(f"LPT{i}" for i in range(1, 10))}
    return (bool(SAFE.fullmatch(name)) and not name.endswith(".")
            and name.lower() != "manifest.json" and stem not in reserved)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_generation(root, name):
    if not isinstance(name, str) or not re.fullmatch(r"[a-f0-9]{32}", name):
        raise ValueError("invalid generation")
    directory = root / "generations" / name
    manifest = json.loads((directory / "manifest.json").read_text("utf-8"))
    if manifest["generation"] != name:
        raise ValueError("generation mismatch")
    files = {}
    if len({k.lower() for k in manifest["files"]}) != len(manifest["files"]):
        raise ValueError("case collision")
    for key, expected in manifest["files"].items():
        if not safe_name(key):
            raise ValueError("unexpected payload")
        data = (directory / key).read_bytes()
        if digest(data) != expected:
            raise ValueError("corrupt " + key)
        files[key] = data
    if not {"base.dat", "state.json"} <= set(files):
        raise ValueError("missing payload")
    json.loads(files["state.json"])
    return files


def load(root):
    current = json.loads((root / "current.json").read_text("utf-8"))
    for name in (current["active"], current.get("previous")):
        if name:
            try:
                return name, read_generation(root, name)
            except (ValueError, OSError, KeyError, json.JSONDecodeError):
                pass
    raise ValueError("no complete generation")


def commit(root, files, before_publish=None):
    if (not {"base.dat", "state.json"} <= set(files) or any(not safe_name(k) for k in files)
            or len({k.lower() for k in files}) != len(files)):
        raise ValueError("invalid payload names")
    root.mkdir(parents=True, exist_ok=True)
    generations = root / "generations"
    generations.mkdir(exist_ok=True)
    previous = load(root)[0] if (root / "current.json").exists() else None
    name = uuid.uuid4().hex
    stage = Path(tempfile.mkdtemp(prefix="stage-", dir=generations))
    try:
        for key, value in files.items():
            (stage / key).write_bytes(value)
        manifest = {"generation": name, "files": {k: digest(v) for k, v in files.items()}}
        (stage / "manifest.json").write_text(json.dumps(manifest, sort_keys=True), "utf-8")
        stage.rename(generations / name)
        read_generation(root, name)
        pointer = root / ("pointer-" + name + ".tmp")
        pointer.write_text(json.dumps({"active": name, "previous": previous}), "utf-8")
        if before_publish:
            before_publish()
        os.replace(pointer, root / "current.json")
    finally:
        if stage.exists():
            shutil.rmtree(stage)
    return name


def export_bundle(root, output):
    name, files = load(root)
    manifest = {"format": "s0-save-1", "files": {k: digest(v) for k, v in files.items()}}
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_STORED) as archive:
        archive.writestr("manifest.json", json.dumps(manifest, sort_keys=True))
        for key, value in files.items():
            archive.writestr(key, value)
    return name


def import_bundle(root, source):
    with zipfile.ZipFile(source) as archive:
        names = archive.namelist()
        if len(names) != len(set(names)) or "manifest.json" not in names:
            raise ValueError("unexpected bundle members")
        if any(item.file_size > 64 * 1024 * 1024 for item in archive.infolist()):
            raise ValueError("oversized bundle member")
        manifest = json.loads(archive.read("manifest.json"))
        expected = set(manifest["files"])
        if (manifest["format"] != "s0-save-1" or not {"base.dat", "state.json"} <= expected
                or any(not safe_name(k) for k in expected) or len({k.lower() for k in expected}) != len(expected)
                or set(names) != expected | {"manifest.json"}):
            raise ValueError("invalid manifest")
        files = {name: archive.read(name) for name in expected}
        for name, data in files.items():
            if digest(data) != manifest["files"][name]:
                raise ValueError("corrupt bundle " + name)
        json.loads(files["state.json"])
    return commit(root, files)


def purchase(base, layer, operation, price, item):
    """Return new layer only; duplicate operation is a no-op."""
    layer = dict(layer)
    layer["operations"] = dict(layer.get("operations", {}))
    if operation in layer["operations"]:
        if layer["operations"][operation] != {"price": price, "item": item}:
            raise ValueError("operation identity conflict")
        return layer
    if price < 0 or base["money"] + layer.get("money_delta", 0) < price:
        raise ValueError("insufficient balance")
    layer["money_delta"] = layer.get("money_delta", 0) - price
    layer["operations"][operation] = {"price": price, "item": item}
    return layer


def base_victory(base, operation, xp):
    base = dict(base)
    base["victories"] = dict(base.get("victories", {}))
    if operation in base["victories"]:
        if base["victories"][operation] != xp:
            raise ValueError("operation identity conflict")
        return base
    base["victories"][operation] = xp
    base["xp"] += xp
    return base


def project(base, layer, enabled, supported_schema=1):
    """All-or-nothing layer application; base is always a safe independent view."""
    view = dict(base)
    view["items"] = list(base.get("items", []))
    if not enabled:
        return {"status": "disabled", "view": view}
    if layer["schema"] != supported_schema or layer["base"] != base["snapshot"]:
        return {"status": "version_or_baseline_mismatch", "view": view}
    if base["money"] + layer["money_delta"] < 0:
        return {"status": "insufficient_balance", "view": view}
    view["money"] += layer["money_delta"]
    view["items"].extend(op["item"] for op in layer["operations"].values())
    view["location"] = layer.get("location", base["location"])
    view["leader"] = layer.get("leader", base["leader"])
    return {"status": "active", "view": view}


def main():
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    exp = sub.add_parser("export"); exp.add_argument("root", type=Path); exp.add_argument("bundle", type=Path)
    imp = sub.add_parser("import"); imp.add_argument("root", type=Path); imp.add_argument("bundle", type=Path)
    args = parser.parse_args()
    print(export_bundle(args.root, args.bundle) if args.command == "export" else import_bundle(args.root, args.bundle))


if __name__ == "__main__":
    main()
