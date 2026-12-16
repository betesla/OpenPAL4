"""Inventory HEF attachment routes, not screenshots or pass/fail verdicts.

Example: python tools/portable/effect_hef_context.py --gamedata <original-gamedata>
  --unpacker <cpk-tool> -o contexts.json
Alternatively --unpacked points to an already unpacked gamedata tree.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

if __package__:
    from .effect_inventory import read
    from .game_database_reader import read_database
else:
    from effect_inventory import read
    from game_database_reader import read_database


CATEGORIES = ("EET_SWORD", "EET_DSWORD", "EET_INSTRUMENT")
ROLES = (("ePT_TIANHE_LV_LMT", ("L",)), ("ePT_LINSHA_LV_LMT", ("L", "R")),
         ("ePT_MENGLI_LV_LMT", ("L",)), ("ePT_ZIYING_LV_LMT", ("R",)))
HOOKS = ("hook_hand", "hook_effect", "hook_blade_a", "hook_blade_b", "hook_blade_c", "hook_blade_d")


def chunks(data):
    """Read only bounded RenderWare chunks; no matching on unrelated frame-name text."""
    i = 0
    while i < len(data):
        if len(data) - i < 12:
            raise ValueError("truncated DFF chunk header")
        kind, size = struct.unpack_from("<II", data, i)
        i += 12
        if size > len(data) - i:
            raise ValueError("truncated DFF chunk")
        yield kind, data[i:i + size]
        i += size


def first(data, kind):
    result = next((b for t, b in chunks(data) if t == kind), None)
    if result is None:
        raise ValueError(f"missing DFF chunk {kind:x}")
    return result


def user_strings(data):
    # Geometry user data 0x11f, same type 3 entries as original_actor.cpp.
    i = 0

    def take(n):
        nonlocal i
        if n > len(data) - i:
            raise ValueError("truncated DFF user data")
        i += n
        return data[i - n:i]

    def word():
        return int.from_bytes(take(4), "little")

    for _ in range(word()):
        take(word())
        kind, count = word(), word()
        if kind == 3 and count <= 1:
            if count:
                yield bytes(take(word())).split(b"\0", 1)[0].decode("ascii", "replace")
        elif kind in (1, 2):
            take(4 * count)
        else:
            raise ValueError("unsupported DFF user-data array")
    if i != len(data):
        raise ValueError("extra DFF user data")


def weapon_hooks(data):
    clump = first(memoryview(data), 0x10)
    geometries = []
    for t, geo in chunks(first(clump, 0x1a)):
        if t != 0x0f:
            continue
        vertices = struct.unpack_from("<I", first(geo, 1), 8)[0]
        properties = [p for k, b in chunks(geo) if k == 3 for p in chunks(b)]
        names = [n for k, b in properties if k == 0x11f for n in user_strings(b)]
        geometries.append((names, vertices, any(k == 0x116 for k, _ in properties)))
    result = {}
    atomics = (b for k, b in chunks(clump) if k == 0x14)
    for i, atomic in enumerate(atomics):
        frame, geometry = struct.unpack_from("<II", first(atomic, 1))
        if geometry >= len(geometries):
            raise ValueError("bad DFF atomic geometry index")
        names, vertices, skinned = geometries[geometry]
        for hook in HOOKS:
            if any(name.startswith(hook) for name in names):
                result.setdefault(hook, dict(atomic=i, frame=frame, geometry=geometry,
                                             vertices=vertices, skinned=skinned))
    return result


def compatible(hooks, kind):
    if "hook_hand" not in hooks:
        return False
    if kind == "strip":
        return ("hook_blade_a" in hooks and "hook_blade_b" in hooks and
                ("hook_blade_c" in hooks) == ("hook_blade_d" in hooks))
    emitter = hooks.get("hook_effect")
    return bool(kind == "particle" and emitter and emitter["vertices"] and not emitter["skinned"])


def routes(weapons, recipes, roles, models):
    def candidates(equipment, kind):
        # ActorManagerPlayerEquipmentAttachments::Refresh, normal equipment branch.
        for slot, (level_field, sides) in enumerate(ROLES):
            level = equipment[level_field]
            if not 0 < level < 0x80000000:
                continue
            hands = []
            for side in sides:
                model = (equipment[f"EA_{side}HAND"] if slot == 1 else "") or equipment["EA_MODEL"]
                hands.append(dict(model=model, body_hook=f"hook_{side}HWeapon",
                                  compatible=compatible(models.get(model, {}), kind)))
            role = roles[1001 + slot]
            yield dict(equipment_id=equipment["ID"], equipment=equipment["EA_NAME"],
                       category=CATEGORIES[equipment["TYPE"]], texture=equipment["EA_TEXTURE"],
                       base_hef=equipment["EA_EF1"], role_id=role["ROLE_ID"], role=role["RA_NAME"],
                       body=role["RA_MODEL"], level=level, hands=hands,
                       ready=all(h["compatible"] for h in hands))

    for w in weapons:
        if w["EA_EF1"]:
            yield w["EA_EF1"], dict(field="Equip.EA_EF1", record=w["ID"],
                                    contexts=list(candidates(w, "strip")))
    for p in recipes:
        if p["TYPE"] != 2:
            continue
        for category, flag in enumerate(CATEGORIES):
            field = f"PRA_EF{category + 2}"
            if not p[field]:
                continue
            eligible = [w for w in weapons if w["TYPE"] == category and p[flag] > 0
                        and w["EA_LING_CAPACITY"] >= p["PRA_NEED_MAGIC"]
                        and not (w["EA_SKILL_ID"] and w["EA_SKILL_ID"] == p["PRA_SKILL_ID"])]
            yield p[field], dict(field="Prescription." + field, record=p["ID"], recipe=p["PRA_NAME"],
                                 magic=p["PRA_NEED_MAGIC"], skill=p["PRA_SKILL_ID"],
                                 contexts=[ctx for w in eligible for ctx in candidates(w, "particle")])


def records(table):
    names = [f["name"] for f in table["fields"]]
    return [dict(zip(names, values, strict=True)) for values in table["rows"]]


def asset(root, name):
    # Database and DFF filenames, including case variants in extracted stock packages.
    if not name or name in (".", "..") or any(c in name for c in "/\\:"):
        raise ValueError(f"invalid asset component {name!r}")
    exact = root / name
    if exact.exists():
        return exact
    return next((p for p in root.iterdir() if p.name.casefold() == name.casefold()), exact)


def collect(root):
    database = asset(asset(root, "database"), "Pal4db.db")
    tables = read_database(database.read_bytes())["tables"]
    roles = {r["ROLE_ID"]: r for r in records(tables["Role"])}
    weapons = [w for w in records(tables["Equip"]) if w["TYPE"] in range(3)]
    script = asset(asset(root, "effect"), "script")
    items = {}
    for path in sorted(script.iterdir()):
        if path.suffix.lower() != ".hef":
            continue
        node, size = read(path)
        if size != path.stat().st_size:
            raise ValueError(f"trailing HEF data in {path}")
        attrs = node["attributes"]
        kind = {1: "strip", 0: "particle"}.get(attrs.get("Hook_Tag", 0), "unknown")
        if kind == "particle" and "Attr_Prt_Texture" not in attrs:
            kind = "unknown"
        key = path.stem.casefold()
        if key in items:
            raise ValueError(f"ambiguous HEF name {key}")
        items[key] = dict(id=path.stem, kind=kind, tag=attrs.get("Hook_Tag"),
                          texture=attrs.get("Attr_StripSystem_Texture", attrs.get("Attr_Prt_Texture")),
                          routes=[])
    if not items:
        raise ValueError("no .hef files")
    source = asset(root, "palweapon")
    models = {}
    for w in weapons:
        names = [w["EA_MODEL"]] if w["TYPE"] != 1 else [
            w["EA_LHAND"] or w["EA_MODEL"], w["EA_RHAND"] or w["EA_MODEL"]]
        for name in names:
            if name not in models:
                folder = asset(source, name)
                models[name] = weapon_hooks(asset(folder, name + ".dff").read_bytes())
    missing = []
    for name, route in routes(weapons, records(tables["Prescription"]), roles, models):
        item = items.get(name.casefold())
        if not item:
            missing.append(dict(id=name, field=route["field"], record=route["record"]))
            continue
        expected = "strip" if route["field"] == "Equip.EA_EF1" else "particle"
        if item["kind"] != expected:
            raise ValueError(f"unexpected hook profile for {name}")
        item["routes"].append(route)
    for item in items.values():
        usable = [c for r in item["routes"] for c in r["contexts"] if c["ready"]]
        item["state"] = "candidate" if usable else "incompatible" if item["routes"] else "unreferenced"
        # Prefer a single, unmodified effect channel when possible; higher-level gear breaks ties.
        if usable:
            item["example"] = min(usable, key=lambda c: (bool(c["base_hef"]), -c["level"], c["role_id"]))
    return dict(schema="pal4-hef-context-v1", count=len(items),
                profiles=Counter(i["kind"] for i in items.values()),
                states=Counter(i["state"] for i in items.values()),
                policy="Static equipment and weapon hook candidates only. No inventory, body pose, playback or visual proof.",
                missing=missing, models=models, effects=list(items.values()))


def from_archives(gamedata, unpacker):
    hashes = {}
    with tempfile.TemporaryDirectory(prefix="hef-") as tmp:
        for name in ("database", "effect", "palweapon"):
            cpk = asset(gamedata, name + ".cpk")
            hashes[cpk.name] = hashlib.sha256(cpk.read_bytes()).hexdigest()
            subprocess.run([str(unpacker), "unpack", "--source-cpk", str(cpk),
                            "--output-dir", str(Path(tmp) / name)], check=True, stdout=subprocess.DEVNULL)
        result = collect(Path(tmp))
    result["archives"] = hashes
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--gamedata", type=Path)
    modes.add_argument("--unpacked", type=Path)
    parser.add_argument("--unpacker", type=Path)
    parser.add_argument("-o", "--output", required=True, type=Path)
    args = parser.parse_args()
    if args.gamedata and not args.unpacker:
        parser.error("--gamedata requires --unpacker")
    result = collect(args.unpacked) if args.unpacked else from_archives(args.gamedata, args.unpacker)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False) + "\n",
                           encoding="utf-8")
    print(result["count"], result["profiles"], result["states"], "missing", len(result["missing"]))


if __name__ == "__main__":
    main()
