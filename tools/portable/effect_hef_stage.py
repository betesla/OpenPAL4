"""Real HEF turntable for a private PAL4 1.1 comparison build.

One visible channel per cue. A real equipment DFF follows a controlled
swing without submitting the prop itself to the world. All matrices and
both RNG streams are observed in the original before VK playback.
"""
import argparse
import json
import math
from pathlib import Path
import struct
import time

if __package__:
    from .effect_frame_gate import FrameGate
    from .effect_original_fixture import generate
else:
    from effect_frame_gate import FrameGate
    from effect_original_fixture import generate

SAMPLES = (2, 5, 10, 15, 22, 30, 40, 51, 60, 72, 84, 96)
TIMES = tuple(t * 17 for t in SAMPLES)


def valid_id(value):
    return (0 < len(value) < 32 and value.isascii()
            and value.replace("-", "").replace("_", "").isalnum())


def prepare(root, baseline, scripts, stage, contexts, names):
    if not names or len(set(names)) != len(names):
        raise ValueError("expected unique HEF names")
    data = json.loads(contexts.read_text(encoding="utf-8"))
    if data.get("schema") != "pal4-hef-context-v1":
        raise ValueError("unknown HEF context schema")
    entries = {row["id"]: row for row in data["effects"]}
    if len(entries) != len(data["effects"]):
        raise ValueError("duplicate HEF context")
    selected = {}
    for name in names:
        if name not in entries or not valid_id(name):
            raise ValueError("unknown HEF: " + name)
        row = entries[name]
        example = row.get("example")
        surrogate = not example
        if surrogate:
            if row["state"] != "unreferenced" or row["kind"] != "particle":
                raise ValueError("no compatible reference model: " + name)
            # Unused variants: explicit family test rig, never a retail association.
            example = entries[name.split("-")[0] + "-11"]["example"]
        hand = example["hands"][0]
        if (not hand["compatible"] or not valid_id(hand["model"])
                or not (scripts / (name + ".hef")).is_file()):
            raise ValueError("missing HEF or incompatible model")
        selected[name] = dict(model=hand["model"], hand=hand["body_hook"],
                              equipment=example["equipment"], role=example["role"],
                              kind=row["kind"], surrogate=surrogate)
    root.mkdir(parents=True, exist_ok=False)
    order = root / "order.txt"
    order.write_text("\n".join(names) + "\n", encoding="ascii")
    out = root / "fixture"
    generate(baseline, scripts, order, out, quiet_scene=True, frame_gate=True,
             stage=stage, hef=True)
    (root / "stage.txt").write_text(str(SAMPLES[-1]) + "\n" + "".join(
        f"{name} {row['model']}\n" for name, row in selected.items()), encoding="ascii")
    (root / "equipment.json").write_text(json.dumps(
        selected, ensure_ascii=False, indent=2), encoding="utf-8")


def held_pose(clock):
    group = clock.word(0x8F6068)
    camera = clock.word(group + 48)
    frame = clock.word(camera + 4)
    pose = struct.unpack("<3f4x3f4x3f4x3f4x", clock.read(frame + 80, 64))
    if not all(math.isfinite(v) for v in pose) or max(
            abs(a - b) for a, b in zip(pose[-3:], (7, 48, -250))) > 0.01:
        raise RuntimeError(f"unexpected camera pose: {pose}")
    return pose


def sample(args, hwnd, clock, names, capture, save):
    root = args.gate_dir
    models = json.loads((root / "equipment.json").read_text(encoding="utf-8"))
    gate = FrameGate(args.pid, hwnd, root, args.gate_start, clock)
    if list(models) != names or args.gate_start != 4000:
        raise ValueError("mismatched HEF cue order or gate")
    for _ in range(200):
        gate.advance(False)
    held_pose(clock)
    if capture().getbbox():
        raise RuntimeError("nonblack HEF stage before first cue")
    with (root / "hef-stage.tsv").open(encoding="ascii") as stream:
        for index, name in enumerate(names):
            folder = args.out / name
            folder.mkdir()
            model = models[name]["model"]
            (folder / "model.txt").write_text(model, encoding="ascii")
            images, timing = {}, {}
            with (folder / "replay.tsv").open("x", encoding="ascii") as replay, \
                    (folder / "pose.tsv").open("x", encoding="ascii") as poses, \
                    (folder / "hooks.tsv").open("x", encoding="ascii") as hooks:
                for frame in range(1, SAMPLES[-1] + 1):
                    if frame == 1:
                        phase = time.time() % 1
                        if phase > .75:
                            time.sleep(1.01 - phase)
                    _, before, stamp = gate.advance(True)
                    after = clock.snapshot()
                    if not before or not after or before[2] or after[2] or after[1] != gate.receipt["clock_ms"]:
                        raise RuntimeError("unsettled original HEF update")
                    if frame == 1:
                        header = stream.readline().split()
                        if len(header) != 5 or header[:3] != ["start", name, model]:
                            raise RuntimeError(f"rejected original HEF {name}: {header}")
                        if header[3] != header[4]:
                            raise RuntimeError("ambiguous HEF creation epoch")
                        print(header[3], before[3], before[4], sep="\t", file=replay)
                    row = stream.readline().split()
                    if len(row) != 29 or int(row[0]) != gate.request or not all(map(math.isfinite, map(float, row[1:]))):
                        raise RuntimeError(f"invalid HEF stage sample {name}: {row}")
                    ms = frame * 17
                    target = ms if frame in SAMPLES else 0
                    print(ms, stamp, after[3], after[4], target, sep="\t", file=replay)
                    print(ms, *held_pose(clock), sep="\t", file=poses)
                    print(*row[1:], sep="\t", file=hooks)
                    if target:
                        images[target] = capture()
                        timing[str(target)] = ms
            save(index, folder, images, timing, (7, 48, 1))
        gate.advance(True)  # release the final XML object and its weapon


def report(root):
    """Score the predefined instants only, never a best-fit frame."""
    if __package__:
        from .effect_sheets import export
    else:
        from effect_sheets import export
    models = json.loads((root / "equipment.json").read_text(encoding="utf-8"))
    if not models or list(models) != (root / "order.txt").read_text(encoding="ascii").splitlines():
        raise ValueError("mismatched equipment inventory and capture order")
    entries = []
    for name, item in models.items():
        if not valid_id(name):
            raise ValueError("invalid HEF name")
        source = root / "original" / name
        if (source / "model.txt").read_text(encoding="ascii").strip() != item["model"]:
            raise ValueError("mismatched recorded equipment model: " + name)
        for file, width in (("hooks.tsv", 28), ("pose.tsv", 13), ("replay.tsv", 5)):
            rows = (source / file).read_text(encoding="ascii").splitlines()
            if file == "replay.tsv":
                rows = rows[1:]
            if len(rows) != SAMPLES[-1]:
                raise ValueError("incomplete original HEF trace: " + name)
            for i, line in enumerate(rows, 1):
                values = line.split()
                if len(values) != width or not all(map(math.isfinite, map(float, values))):
                    raise ValueError("invalid original HEF trace: " + name)
                if file != "hooks.tsv" and int(values[0]) != i * 17:
                    raise ValueError("invalid original HEF clock: " + name)
                if file == "replay.tsv" and int(values[-1]) != (i * 17 if i in SAMPLES else 0):
                    raise ValueError("invalid original HEF targets: " + name)
        route = "同类挂点测试，非原配" if item["surrogate"] else "原配挂点"
        label = f"{route} · {item['equipment']} / {item['model']} / {item['hand']} · 单通道标准摆动"
        entries.append(dict(id=name, type="hef", file=name + ".hef", fixture=label))
    inventory = root / "inventory.json"
    inventory.write_text(json.dumps(dict(effects=entries), ensure_ascii=False, indent=2),
                         encoding="utf-8")
    export(inventory, root, TIMES)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    setup = commands.add_parser("prepare", help="Prepare a new private comparison directory")
    for field in ("root", "baseline", "scripts", "stage", "contexts"):
        setup.add_argument("--" + field, type=Path, required=True)
    setup.add_argument("names", nargs="+")
    scoring = commands.add_parser("report", help="Produce side-by-side pages and strict RGB metrics")
    scoring.add_argument("--root", type=Path, required=True)
    options = vars(parser.parse_args())
    action = options.pop("command")
    (prepare if action == "prepare" else report)(**options)
