"""Build a private original-game content fixture. Does not install or launch anything."""

import argparse
import hashlib
import json
import pathlib
import re
import struct

# PAL4Plus CS 1.3.1. Never splice a different build's script by guessed offsets.
HASHES = {
    "script.cs": "967019921335bf9aa794c0a5fa0f1ef671dec797dbad5bc801a2da230d1621e6",
    "Q01.cs": "9a42acc61b58055fe1c929a072104f49afd506a3ac9c4c8658b1682be3dffba3",
}


def sized(s):
    return struct.pack("<I", len(s)) + s


def record(i, x, y):
    out = sized(f"{i:03}".encode() + b"\0") + struct.pack(
        "<6fIIfIfII", x, y, 0, 0, 0, 0, 4294967295, 4294967295, 250, 1, 2.0, 1, 0
    )
    out += (
        struct.pack("<II", 1, 1)
        + sized(b"ScriptCameraLocalDataCache")
        + struct.pack("<II", 0, 1)
        + sized(b"SCLD_Extend")
        + struct.pack("<I", 6)
    )
    for label, z in [("eye", -250), ("lookat", 0)]:
        for k, v in zip("xyz", [x, y, z]):
            out += (
                struct.pack("<I", 2)
                + sized(f"SCLD_Extend_{label}_{k}".encode())
                + struct.pack("<f", v)
            )
    return out + bytes(4)


def generate(baseline, scripts, order, out, origin=None, offset_y=1, quiet_scene=False, sync=False,
             isolate=False, stage=None, frame_gate=False, hef=False, battle_stage=None):
    for file, digest in HASHES.items():
        if hashlib.sha256((baseline / file).read_bytes()).hexdigest() != digest:
            raise ValueError("Unexpected CS version: " + file)
    fx = order.read_text(encoding="utf-8-sig").splitlines()
    if not 1 <= len(fx) <= 1000 or len(set(map(str.casefold, fx))) != len(fx):
        raise ValueError("Expected 1-1000 unique effect names")
    if battle_stage and not (stage and isolate and quiet_scene and frame_gate and not hef):
        raise ValueError("battle background requires quiet isolated frame-gated EFT cues")
    if stage is not None and origin is None:
        origin = (7, 48)
    if hef and (not frame_gate or stage is None or origin != (7, 48) or len(fx) > 128):
        raise ValueError("HEF requires isolated comparison stage and fixed camera")
    if origin is not None and len(fx) != 1 and not isolate and not hef:
        raise ValueError("A scene origin requires a single effect to prevent carry-over")
    for name in fx:
        if (
            not re.fullmatch(r"[-.\w]+", name, re.ASCII)
            or not (scripts / (name + (".hef" if hef else ".eft"))).is_file()
        ):
            raise ValueError("Invalid or missing effect: " + name)
    out.mkdir(parents=True, exist_ok=False)
    dest = out / "content/gamedata/editData/script"
    dest.mkdir(parents=True)
    orig = (baseline / "script.cs").read_bytes()
    (dest / "script.cs").write_bytes(re.sub(rb'    giPlayMovie\("[^"]+"\);', b"", orig))
    q = (baseline / "Q01.cs").read_bytes()
    pos = q.index(b"{", q.index(b"void func2001()")) + 1
    intro = """
    giCameraSetCollide(false);
    giPlayerSetLeader(0);
    giCameraAutoSeek(false);
    giPlayerLock();
    giPlayerCurrentSetPos(7.0, 7.0, -22.0);
    giArenaReady();
    giPlayerSetVisible(0, false);
    giCameraSetDistOptEnable(false);
    giCameraSetMode(0, true);
    giCameraSeekToPlayer();
    giCameraCtrlYPRD(0.0, 0.0, 0.0, 250.0, true);
    giFlashInBlack(0.1, true);
    giWait(1.0);
"""
    if quiet_scene:
        # Q01's background H_076 keeps consuming the shared CRT stream even
        # outside the camera. Delay the ambient spawns in the private fixture
        # only. QA aliases below still use the untouched source, including H_076.
        ambient = (scripts / "H_076.eft").read_bytes()
        if hashlib.sha256(ambient).hexdigest() != (
            "7ffc4b2bacba1bbf5f08d119904da05729451ecea4e137e9ba736395430ade0c"
        ):
            raise ValueError("Unknown Q01 ambient effect")
        key = b"Attr_Task_Wait_Time"
        if ambient.count(key + bytes(4)) != 4:
            raise ValueError("Unexpected Q01 ambient task list")
        path = dest.parents[1] / "effect/script/H_076.eft"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(ambient.replace(key + bytes(4), key + struct.pack("<f", 86400)))
    if stage is not None:
        if __package__:
            from .effect_original_stage import make_stage
        else:
            from effect_original_stage import make_stage
        room = dest.parents[1] / "PALWorld/Q01/N01"
        make_stage(stage, room)
        if battle_stage:
            if __package__:
                from .effect_original_stage import install_battle_background
            else:
                from effect_original_stage import install_battle_background
            scene = install_battle_background(battle_stage, room)
            (out / "scene.json").write_text(json.dumps(scene), encoding="utf-8")
        intro += '    giSetNpcVisible("MN001", false);\n'
        for prop in ("MO001", "MO002", "MO003", "effect001"):
            intro += f'    giSetObjectVisible("{prop}", false);\n'
    placements = {}
    cam = struct.pack("<I", 1 if hef else len(fx))
    intro += '    giCameraPrepare("FXQ");\n'
    setup = intro
    if frame_gate:
        # Reach the private comparison checkpoint once, before any measured cue.
        # Arena reloads use the unmodified setup, not a second checkpoint.
        intro = intro.replace("    giArenaReady();",
                              "    giArenaReady();\n    giPlayerUnLock();\n"
                              "    giWait(0.1);\n    giPlayerLock();")
    for i, name in enumerate(fx):
        # Never reuse a cell without reloading the arena.
        x, y = origin if origin is not None else (
            5000 + (i % 32) * 1600, 1000 + (i // 32) * 1600
        )
        placements[name] = [x, y, offset_y]
        if hef:
            if not i:
                cam += record(i, x, y)
                intro += '    giCameraRunSingle("000", true);\n    giWait(600.0);\n'
            continue
        cam += record(i, x, y)
        label = f"QA{i:04}"
        path = dest.parents[1] / "effect/script" / (label + ".eft")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes((scripts / (name + ".eft")).read_bytes())
        if isolate and i:
            # A scripted giArenaLoad returns to this function, *not* the
            # map initializer. Rebind the camera in the new empty arena.
            intro += '    giArenaLoad("Q01", "N01", "", true);\n' + setup
        intro += f"""
    giCameraRunSingle("{i:03}", true);
    giWait(0.20);
    giEffectPlay("{label}", 1, {x}.0, {y + offset_y}.0, 1.0);
    giWait({5.00 if sync else 7.50:.2f});
"""
    intro += '    giTalk("FX END", "");\n    giWait(180.0);\n    return;\n'
    (dest / "Q01.cs").write_bytes(
        q[:pos] + intro.replace("\n", "\r\n").encode() + q[pos:]
    )
    (out / "names.json").write_text(json.dumps(fx))
    (out / "origins.json").write_text(json.dumps(placements), encoding="utf-8")
    camfile = dest.parent / "scene/Q01/N01/FXQ.cam"
    camfile.parent.mkdir(parents=True, exist_ok=True)
    camfile.write_bytes(cam)

    manifest = {
        "schema": 1,
        "kind": "content",
        "id": "local.fx_audit",
        "name": "Effect comparison",
        "version": "0.1.0",
        "author": "Local QA",
        "description": "Private effect comparison scene",
        "supports": ["pal4_rw_11"],
        "dependencies": [{"id": "pal4plus.cs_scripts", "min_version": "1.3.1"}],
    }
    (out / "mod.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("baseline", "scripts", "order", "out"):
        parser.add_argument("--" + name, type=pathlib.Path, required=True)
    parser.add_argument("--origin", nargs=2, type=int, metavar=("X", "Y"),
                        help="Single-effect in-scene visibility check instead of the remote grid")
    parser.add_argument("--offset-y", type=int, default=1,
                        help="Effect height relative to camera target, as in the VK capture")
    parser.add_argument("--quiet-scene", action="store_true",
                        help="Delay Q01 ambient H_076 so its emitters do not consume the test CRT stream")
    parser.add_argument("--sync", action="store_true",
                        help="5 s cue spacing only for the 4 s clock replay window")
    parser.add_argument("--isolate", action="store_true",
                        help="Reload the private test arena between cues to clear resident emitters")
    parser.add_argument("--stage", type=pathlib.Path,
                        help="Unpacked Q01 N01 room for a blank in-bounds stage (defaults to 7,48)")
    parser.add_argument("--battle-stage", type=pathlib.Path,
                        help="Unpacked CombatWorld/M01 for real battle scene comparisons")
    parser.add_argument("--frame-gate", action="store_true",
                        help="Reach the comparison startup checkpoint before the first cue")
    generate(**vars(parser.parse_args()))
