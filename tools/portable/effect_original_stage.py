"""Private Q01 comparison stages. Never write into the source scene."""

import hashlib
import struct
import shutil


def chunks(data, pos, end):
    while pos < end:
        kind, size, _ = struct.unpack_from("<III", data, pos)
        pos += 12
        if pos + size > end:
            raise ValueError("truncated stage chunk")
        yield kind, pos, pos + size
        pos += size


def empty_room(data, start, end):
    # The stock world tree also admits effect clumps. Removing the BSP
    # altogether, or moving the test outside it, can suppress those models.
    for kind, pos, stop in chunks(data, start, end):
        if kind in (11, 10):  # RW World, PlaneSect
            empty_room(data, pos, stop)
        elif kind == 9:  # AtomicSect
            block, length, _, _, triangles, vertices = struct.unpack_from("<6I", data, pos)
            if block != 1 or length != 44 + triangles * 8 + vertices * 36 or pos + length + 12 > stop:
                raise ValueError("unsupported private world sector")
            # Collapse only the room triangles. Keep bounds, sector topology,
            # material groups, camera and the separate gameplay floor intact.
            first = pos + 12 + 44
            data[first:first + vertices * 12] = data[first:first + 12] * vertices


def make_stage(source, dest):
    if dest.exists():
        raise ValueError("expected a new private stage directory")
    room = bytearray((source / "N01.bsp").read_bytes())
    props = bytearray((source / "N01_clipNA.dff").read_bytes())
    if (hashlib.sha256(room).hexdigest() != "54de48f211066718319bfb9826f6612287599329c2e3b117cc4f447a679ffb80"
            or hashlib.sha256(props).hexdigest() != "a5e9bb5e09a8287862a4e75c0800f6a26fbf0ae99327f6fd7b0e8e11096dd622"):
        raise ValueError("unexpected Q01 N01 comparison stage")
    empty_room(room, 0, len(room))
    for kind, pos, stop in chunks(props, 0, len(props)):
        if kind == 16:
            for sub, offset, _ in chunks(props, pos, stop):
                if sub == 20:  # only the room's decorative atomics
                    props[offset + 12 + 8] &= ~4
    dest.mkdir(parents=True)
    (dest / "N01.bsp").write_bytes(room)
    (dest / "N01_clipNA.dff").write_bytes(props)



SIGNAL_EFFECTS = ("H_094", "H_213", "M_011", "OM03")


def install_battle_background(source, dest):
    """Mount an untouched retail combat BSP in the private script host only."""
    assets = {
        "M01.bsp": "281580c5044767d590cf85e2487f248cc7b8a3a87cddcfa9f82f885353b9e45b",
        "M01_ltMap.cfg": "2cab7c77b1778f4aa9da6a9cf3d2af69c00ff92b9707b377460e13e299592570",
    }
    if not (dest / "N01_clipNA.dff").is_file():
        raise ValueError("missing isolated Q01 scene host")
    for name, digest in assets.items():
        if hashlib.sha256((source / name).read_bytes()).hexdigest() != digest:
            raise ValueError("unexpected CombatWorld/M01 asset: " + name)
    for name in assets:
        shutil.copyfile(source / name, dest / name.replace("M01", "N01", 1))
    for path in source.iterdir():
        if path.suffix.lower() in (".dds", ".png", ".bmp", ".tga"):
            shutil.copyfile(path, dest / path.name)
    return dict(scene="CombatWorld/M01", assets=assets)
