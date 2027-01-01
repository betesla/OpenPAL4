"""Disposable Windows fixture: signed grid-world handoff, GPU replay and rollback."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "combat"))
from live import displays
from handoff import bind_engine, local_entry_config, rollback_engine, verified_game
from engines import EngineStore, grid_world
from manager import Manager, atomic, file_digest, read
from selection import choose_world


def check(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def replay(manager, store, path, profile, commands):
    path.mkdir()
    steps = [dict(op="move", direction=item) if item in ("east", "west", "south", "north")
             else dict(op=item) for item in commands.split()]
    action = path / "commands.json"
    atomic(action, steps)
    binding = manager.status()["binding"]
    branch = store.branches / binding["branch"]
    world = profile["base"]
    check(not (branch / "mod-root/saves").exists(), "save under signed root")
    selected = set(profile["enabled"]) | {world}
    check({p.stem for p in (branch / "mod-root/library").iterdir()} == selected, "inactive package leaked")

    def hidden(argv, **opts):
        check(argv[1:3] == ["--world", branch / "mod-root"] and argv[-1] == "--play"
              and "--data" not in argv, "not a managed data-independent world launch")
        env = opts["env"]
        for key in list(env):
            if key.upper().startswith(("VK_", "SDL_")):
                del env[key]
        env.update(PAL4_TEST_DISPLAY="1", __COMPAT_LAYER="HIGHDPIAWARE")
        with (path / "log.jsonl").open("wb") as log, (path / "stderr.log").open("wb") as err:
            opts.update(stdout=log, stderr=err)
            atomic(path / "monitors.json", displays())
            return subprocess.run([*argv, "--world-test", action], timeout=120, **opts)

    verified_game(manager, store, run=hidden, require_data=True)
    rows = [json.loads(line) for line in (path / "log.jsonl").read_bytes().splitlines() if line.startswith(b"{")]
    check(len(rows) == len(steps)+1 and all(r["world"] == world and r["lock"] == binding["lock"]
          for r in rows), "wrong runtime world or lock")
    check(len(list((path / "frames").glob("*.bmp"))) == len(rows), "missing rendered frame")
    check(not (branch / "mod-root/saves").exists(), "save written into signed root")
    check((branch / "user/save/world.dat").read_bytes().startswith(b"P4LAY001"), "missing private world slot")
    return rows


def verify(exe, proof, output):
    # Source installation is read only. Reinstall the same signed image and
    # packages in a new manager, without importing any previous player branch.
    config = local_entry_config(exe.with_name("manager-launch.json"))
    source = EngineStore(config["engineRoot"])
    slot = source.status()["active"]["slot"]
    manifest = source._metadata(slot)
    publisher = manifest["nativeSource"]
    output.mkdir(parents=True, exist_ok=False)
    store = EngineStore(output / "engines")
    store.trust(publisher, read(source.keys, {})[publisher], accept_native=True)
    original = source.slots / slot
    shutil.copyfile(original / "payload.zip", output / manifest["file"])
    shutil.copyfile(original / "manifest.json", output / "manifest.json")
    check(store.install(output / "manifest.json", original / "signature") == slot, "slot mismatch")
    manager = Manager(output / "manager", config["host"])
    profile = read(proof / "world.profile.json", {})
    golden = read(proof / "world.lock", {})
    classic = read(proof / "classic.profile.json", {})
    check(grid_world(golden), "expected a grid world baseline")
    previous = Path(config["managerRoot"])
    packages = read(previous / "state.json", {})["installed"]
    entries = []
    for name in [classic["base"], profile["base"], *profile["enabled"]]:
        item = packages[name]
        manager.trust_package(name, name, item["key"])
        entries.append({"author":name, "id":name, "sha256":item["sha256"],
                        "path":previous / "store" / (item["sha256"]+".p4mod")})
    manager.install_batch(entries, approved_authors=[entry["author"] for entry in entries])
    first = bind_engine(manager, store, slot, candidate=manager.preview(classic))
    grid = choose_world(classic, profile["base"], manager.status()["installed"])
    selected = manager.preview(profile)
    check(selected["plan"]["lock"] == golden, "world plan differs from PC reference")
    bound = bind_engine(manager, store, slot, candidate=selected)
    start = replay(manager, store, output / "first", profile,
                   "east east interact west west south south east east east attack save")
    check(start[-1]["view"]["mode"] == "battle" and start[-1]["journal"], "fixture battle not reached")
    before = store.branches / bound["branch"] / "user/save/world.dat"
    initial_hash = file_digest(before)
    alone = bind_engine(manager, store, slot, candidate=manager.preview(grid))
    detached = replay(manager, store, output / "detached", grid, "load attack save")
    check(detached[1]["view"] == start[-1]["view"] and detached[1]["layers"] == 0, "detached load")
    restored = bind_engine(manager, store, slot, candidate=manager.preview(profile))
    end = replay(manager, store, output / "restored", profile, "load attack east east east interact save")
    check(end[1]["journal"] == start[-1]["journal"] and end[-1]["view"]["mode"] == "won"
          and end[-1]["view"]["hp"] == 6, "journal or victory missing")
    for expected in (alone, bound, first):
        check(rollback_engine(manager, store) == expected, "incorrect private branch rollback")
    check(file_digest(before) == initial_hash and not (store.branches / first["branch"] / "user/save/world.dat").exists(),
          "cross-branch write")
    result = {"first": first, "grid": bound, "detached": alone, "restored": restored,
              "frames":len(start)+len(detached)+len(end), "final":end[-1], "rollback":"PASS"}
    atomic(output / "world.json", result)
    print(json.dumps(result))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("manager", "proof", "output"):
        parser.add_argument("--"+field, type=Path, required=True)
    args = parser.parse_args()
    verify(args.manager.resolve(strict=True), args.proof.resolve(strict=True), args.output.resolve())
