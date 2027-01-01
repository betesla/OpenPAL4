"""Sign and exercise the unpacked SDK without a game installation or any network."""
import argparse
import json
from pathlib import Path
import shutil

from sdk_runtime import Lab, load, profile, require, write


def journey():
    # Host invokes the signed world API. This does not claim disk save or device testing.
    ops = [1, 1, 5, 2, 2, 4, 4, 1, 1, 1, 6, 6, 6, 1, 1, 1, 5]
    return ([("lantern.isle", "startWorld", 1, 1)] +
            [("lantern.isle", "command", step, None) for step in ops] +
            [("lantern.isle", "field", 5, 2), ("lantern.log", "record", 0, 7)])


def exercise(lab, clang):
    packages = {name:lab.build(name, clang) for name in sorted(lab.sources)}
    initial = profile("demo.power", "demo.cap", "demo.art", "demo.a", "demo.c", "demo.trial")
    lab.install(packages, initial)
    runs = {"initial":lab.run(initial, [("demo.c", "query", 3, 8)], publish=True)}
    runs["providerB"] = lab.run(profile("demo.b", "demo.c"), [("demo.c", "query", 3, 9)])
    runs["privateHooks"] = lab.run(profile("demo.a", "demo.c", "demo.d"), [("demo.c", "query", 3, 19)])
    runs["official"] = lab.run(profile())
    runs["story"] = lab.run(profile("demo.trial", "demo.wardrobe", "demo.blade", "demo.market", "demo.direction"))
    runs["shader"] = lab.run(profile("demo.detail", "demo.wet", "demo.lighting", "demo.grade"))
    runs["rune"] = lab.run(profile("demo.detail", "demo.wet", "demo.lighting", "demo.grade", "demo.rune"))
    for name in ("mark", "rim"):
        require(runs["rune"]["resources"]["shader/demo.rune/"+name]["source"] == "demo.rune",
                "namespaced signed material missing")
    runs["lights"] = lab.run(profile("demo.sun", "example.lanterns"))
    runs["dusk"] = lab.run(profile("demo.dusk", resources={"shader/forward":"demo.dusk"}))
    runs["services"] = lab.run(profile("demo.formation", "demo.presentation", "demo.costume",
                                       "demo.tactics", "demo.link", providers={"combat.physical":"demo.tactics"}),
                               [("demo.link", "strike", 5, 6), ("demo.link", "strike", 5, 6),
                                ("demo.link", "strike", 5, 7)])
    runs["chat"] = lab.run(profile("demo.parallel", capabilities=["network.session"]),
                           [("demo.parallel", "consumeGameInput", 1, 0), ("demo.parallel", "ghostOpacity", 1, 45)])
    runs["world"] = lab.run(profile("lantern.log", base="lantern.isle"), journey())
    runs["restored"] = lab.run(profile())
    require(runs["restored"]["lock"] == runs["official"]["lock"], "official lock changed")
    require(set().union(*(set(row["profile"]["enabled"]) | {row["profile"]["base"]} for row in runs.values()))
            == set(packages), "an author sample was never activated")
    for suite, owners in {
        "official":{"shader/forward":"pal4.base", "story/rules":"pal4.base", "economy/rules":"pal4.base",
                    "presentation/services":"pal4.base", "combat/formation":"pal4.base"},
        "story":{"story/replacement":"demo.direction", "economy/replacement":"demo.market"},
        "services":{"combat/formation":"demo.formation", "presentation/services":"demo.presentation"},
        "shader":{"shader/"+stage:"demo."+stage for stage in ("grade","wet","lighting","detail")},
        "lights":{"render/light/sun":"demo.sun", "render/light/points":"example.lanterns"},
        "dusk":{"shader/forward":"demo.dusk"}, "world":{"world/grid":"lantern.isle"}
    }.items():
        for key, owner in owners.items():
            require(runs[suite]["resources"][key]["source"] == owner, (suite, key, owner))
    require(runs["services"]["providers"]["combat.physical"] == ["demo.tactics"], "wrong physical provider")

    updated = lab.output / "update"
    shutil.copytree(lab.sources["demo.power"], updated)
    manifest = load(updated / "mod.json")
    manifest["version"] = "1.0.1"
    manifest["settings"]["percent"]["default"] = 50
    write(updated / "mod.json", manifest)
    lab.install({"demo.power":lab.build("demo.power", clang, updated, "-1.0.1")}, initial)
    runs["update"] = lab.run(initial, publish=True)
    require(runs["update"]["lock"] != runs["initial"]["lock"], "new package did not change lock")
    rolled = lab.manager.rollback()
    require(rolled["planned"] == Path(runs["initial"]["root"]).name, "rollback changed target")
    runs["disabled"] = lab.run(profile(), publish=True)
    lab.manager.uninstall("demo.power")
    require("demo.power" not in lab.manager.status()["installed"], "uninstall failed")
    return dict(projects=len(packages), publicKey=lab.public, runs=runs, rollback=rolled,
                scope="Signed package, runtime resource and guest checks; no game, GPU, device or public release")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("sdk", "host", "key", "clang", "output"):
        parser.add_argument("--"+key, type=Path, required=True)
    parser.add_argument("--matrix", action="store_true")
    parser.add_argument("--contracts", type=Path, help="Optional local native test directory; requires --matrix")
    args = parser.parse_args()
    if args.contracts and not args.matrix:
        parser.error("--contracts requires --matrix")
    lab = Lab(args.sdk, args.host, args.key, args.output)
    result = exercise(lab, args.clang)
    write(lab.output / "selftest.json", result)
    if args.matrix:
        from matrix import verify
        verify(args.sdk, args.host, args.key, lab.output, lab.output / "matrix", args.contracts)
    print(json.dumps({"ok":True, "projects":result["projects"], "matrix":args.matrix, "output":str(lab.output)}))


if __name__ == "__main__":
    main()
