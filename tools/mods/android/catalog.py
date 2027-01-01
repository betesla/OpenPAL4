"""Stage a private APK catalog from signed PC artifacts; compare desktop plans without building a game."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
from build import archive, encode, sign

BASE = "pal4.base"
ISLE = "lantern.isle"
TRIAL = "demo.swim"
DUEL = "demo.duel"
FORMATION = "combat/formation"
HOOK = "pal4.base/physical::physical.magnitude(f32)->f32"
SHOWCASE = [TRIAL, "demo.formation", "demo.presentation"]
SWIM_SHA = "3e843dad2f75c3f7f6aa35fb0cfaf6cce48c671513d6287826b21148b5c2278e"

# This is presentation data only. The native reader authenticates every
# package and determines its actual id, version, dependencies and behavior.
LABELS = {
    BASE: ("官方基础包", "base", "原版剧情、经济、战斗、演出及前向程序。物理伤害使用 TypeScript 与 Wasm。"),
    TRIAL: ("泳装试穿", "actors", "替换 106、107 角色模型和动作，提供两个独立试穿存档。"),
    "demo.formation": ("四人出战", "combat", "临时上阵四人并显示敌方信息。与双人出战共用阵容设置。"),
    "demo.presentation": ("快速演出", "presentation", "加快文字与战斗演出，调整镜头与输入。键盘快捷键需要外接键盘。"),
    DUEL: ("双人出战", "combat", "仅上阵前两名角色，关闭敌方信息。与四人出战同时启用时，请选择阵容来源。"),
    "demo.power": ("物理伤害增强", "hook", "TypeScript 后置 Hook：物理伤害幅度默认提高 20%。"),
    "demo.cap": ("物理伤害限幅", "hook", "后置 Hook：将物理伤害幅度限制到 100。与增强同时使用时顺序会影响结果。"),
    "demo.blade": ("神剑商店", "economy", "章节内花费 200 文购买神剑，攻击加 50；交易由扩展层记录。"),
    "demo.market": ("商铺折扣与任务赠礼", "economy", "指定商铺 shop031 的道具价格为八折，指定支线接取时发放赠礼。"),
    "demo.direction": ("剧情演出调整", "story", "修改 M01 入口淡入和镜中试炼演出节奏；只作用于指定节点。"),
    "demo.dusk": ("暮色光照", "shader", "替换世界前向片元程序；需要设备端运行时着色器编译支持。"),
    ISLE: ("灯笼岛", "world", "独立世界基础包，不与仙四基础包叠加。需切换独立世界配置。"),
    "lantern.log": ("灯笼岛日志", "world", "仅在灯笼岛独立世界中启用，依赖 world.grid 接口。"),
}
TRIAL_FILES = ("10.dat", "11.dat", "106.png", "107.png")


def check(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def read(path):
    return json.loads(path.read_bytes())


def external(path):
    path = path.resolve()
    check(not path.is_relative_to(REPO), "Private assets and keys must stay outside the repository")
    return path


def native(host, *command, expected=None):
    result = subprocess.run([str(host), *map(str, command)], capture_output=True, timeout=120)
    reply = json.loads(result.stdout)
    if expected:
        error = reply.get("error", {})
        check(result.returncode and error.get("code") == expected, f"Expected {expected}: {error}")
        return error
    check(not result.returncode and reply.get("ok"), f"PC reader rejected input: {reply.get('error')}")
    return reply["data"]


def sign_duel(destination, key):
    # This fixture is data only. Reuse the existing archive/signature format
    # directly, without invoking TypeScript, Wasm or any compiler.
    project = HERE / DUEL
    metadata = read(project / "mod.json")
    check(metadata["resources"] == {FORMATION: "content/formation.json"}, "Wrong conflict fixture")
    metadata["functions"] = []
    content = {"mod.json": encode(metadata), "content/formation.json": (project / "content/formation.json").read_bytes()}
    destination.write_bytes(archive(content, key))
    return sign("public", key).decode().strip()


def original(args, package):
    pc = args.pc
    if package == TRIAL:
        signed = args.swim / "signed/1.1.0.p4mod"
        check(digest(signed) == SWIM_SHA == digest(args.trial / "demo.swim.p4mod"), "Swim archive changed")
        return signed, args.trial / "trust.json"
    if package in ("demo.cap", "demo.power"):
        return args.hooks / f"library/{package}.p4mod", args.hooks / "trust.json"
    if package in (ISLE, "lantern.log"):
        return pc / f"isle1/library/{package}.p4mod", pc / "isle1/trust.json"
    if package == "demo.blade":
        return pc / f"story8q/artifacts/{package}.p4mod", pc / "story8q/pc/trust.json"
    group = {BASE: "classic", "demo.dusk": "dusk", "demo.market": "replace", "demo.direction": "replace"}
    return pc / f"sets8q/artifacts/{package}.p4mod", pc / f"sets8q/{group.get(package, 'four')}/trust.json"


def trial_files(source, dest):
    for name in TRIAL_FILES:
        path = source / name
        with path.open("rb") as f:
            start = f.read(52)
        if name.endswith(".dat"):
            check(len(start) == 52 and struct.unpack_from("<I", start, 48)[0] == 10600, f"Unexpected save: {name}")
        else:
            check(start.startswith(b"\x89PNG\r\n\x1a\n") and path.stat().st_size <= 6 << 20, f"Bad preview: {name}")
        shutil.copyfile(path, dest / name)
        check(digest(path) == digest(dest / name), f"Different trial file: {name}")
    check(digest(dest / "10.dat") != digest(dest / "11.dat"), "Identical trial saves")


def stage(args, folder, proof):
    library = folder / "packages"
    library.mkdir()
    keys = {}
    for package in LABELS:
        out = library / (package + ".p4mod")
        if package == DUEL:
            keys[package] = sign_duel(out, args.key)
        else:
            source, trusted = original(args, package)
            keys[package] = read(trusted)[package]
            shutil.copyfile(source, out)
            check(digest(source) == digest(out), f"Different package: {package}")
    trust = proof / "trust.json"
    trust.write_bytes(encode(keys))
    trial_files(args.trial, folder)
    return describe(args.host, folder, proof, keys)


def describe(host, folder, proof, keys):
    library, trust = folder / "packages", proof / "trust.json"
    index = {"base": BASE, "packages": []}
    for package, (title, category, description) in LABELS.items():
        file = library / (package + ".p4mod")
        manifest = native(host, "inspect", file, trust)
        role = "base" if package in (BASE, ISLE) else "extension"
        check(manifest["id"] == package and manifest["role"] == role, f"Wrong package identity: {package}")
        check(file.stat().st_size <= 64 << 20, f"Oversized package: {package}")
        if package == TRIAL:
            check(manifest["version"] == "1.1.0" and len(manifest["resources"]) == 122, "Unexpected swim version")
        if package == BASE:
            check(manifest["entry"] == "src/physical.ts" and manifest["wasm"] == "dist/module.wasm"
                  and "combat.physical" in manifest["provides"]
                  and {"combat/formation", "story/rules", "economy/rules", "presentation/services",
                       "shader/forward"} <= manifest["resources"].keys(), "Incomplete PC base")
        profile = ISLE if category == "world" else BASE
        info = dict(id=package, name=title, description=description, version=manifest["version"],
                    author="本机签名示例" if package == DUEL else "OpenPAL4 · PC VK",
                    size=file.stat().st_size, sha256=digest(file), key=keys[package],
                    system=package == BASE, default=package == BASE,
                    trial=package == TRIAL, type=category, role=role, profileBase=profile,
                    capabilities=manifest.get("requires", {}).get("capabilities", []))
        index["packages"].append(info)
        (proof / f"{package}.inspect.json").write_bytes(encode(manifest))
    (folder / "index.json").write_bytes(encode(index))
    return index


def plans(host, library, proof, classic):
    trust = proof / "trust.json"
    results = {}
    def plan(name, profile, expected=None):
        profile_path = proof / (name + ".profile.json")
        profile_path.write_bytes(encode(profile))
        result = native(host, "plan", library, trust, profile_path, expected=expected)
        if expected:
            (proof / (name + ".error.json")).write_bytes(encode(result))
            results[name] = result
            return result
        lock = result["lock"]
        check(lock["capabilities"] == [] and not lock["degraded"], f"Unexpected capabilities or degradation: {name}")
        (proof / (name + ".lock")).write_bytes(encode(lock))
        results[name] = result["lockSha256"]
        return lock

    def profile(*extra):
        return {"base": BASE, "enabled": SHOWCASE + list(extra)}

    check(plan("classic", {"base": BASE, "enabled": []}) == read(classic), "Different PC classic lock")
    check(plan("default", {"base": BASE, "enabled": []}) == read(classic), "Different clean install lock")
    active = plan("showcase", profile())
    check(active["providers"]["combat.physical"] == [BASE], "Wrong physical provider")
    resources = active["resources"]
    check(resources[FORMATION] == "demo.formation" and resources["presentation/services"] == "demo.presentation"
          and sum(owner == TRIAL for owner in resources.values()) == 122, "Missing selected extension")
    conflict = plan("collision", profile(DUEL), "resource.choice")
    check(conflict["field"] == "resources." + FORMATION and
          set(conflict["details"]["candidates"]) == {DUEL, "demo.formation", BASE},
          "Conflict did not expose all three formation providers")
    for selected in (DUEL, "demo.formation", BASE):
        lock = plan("choice-" + selected, dict(profile(DUEL), resources={FORMATION: selected}))
        check(lock["resources"][FORMATION] == selected, f"Wrong winning resource: {selected}")
    extras = profile("demo.blade", "demo.market", "demo.direction", "demo.dusk", "demo.power", "demo.cap")
    lock = plan("extras", extras)
    check(lock["resources"]["economy/offer"] == "demo.blade"
          and lock["resources"]["story/replacement"] == "demo.direction"
          and lock["resources"]["economy/replacement"] == "demo.market"
          and lock["resources"]["shader/forward"] == "demo.dusk", "Lost author resource")
    for order in (["demo.power/boost", "demo.cap/limit"], ["demo.cap/limit", "demo.power/boost"]):
        chosen = plan("last-" + order[-1].split("/")[0], dict(extras, hookOrder={HOOK: {"after": order}}))
        check(chosen["hooks"][HOOK]["after"] == order, "Hook order not applied")
    world = plan("world", {"base": ISLE, "enabled": ["lantern.log"]})
    check(world["providers"]["world.grid"] == [ISLE] and BASE not in world["packages"], "World must be independent")
    (proof / "results.json").write_bytes(encode(results))
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pc", "swim", "trial", "hooks", "host", "key", "stage", "proof"):
        parser.add_argument("--" + name, required=True, type=Path)
    args = parser.parse_args()
    args.key, args.stage, args.proof = map(external, (args.key, args.stage, args.proof))
    check(args.key.is_file() and not args.key.is_relative_to(args.stage.parent), "Use a private external signing key")
    check(not args.proof.is_relative_to(args.stage.parent), "Do not package PC reports")
    check(not args.stage.exists(), "Select a new private APK staging folder")
    args.proof.mkdir(parents=True, exist_ok=False)
    args.stage.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.stage.parent.parent) as tmp:
        root = Path(tmp) / "mods"
        root.mkdir()
        index = stage(args, root, args.proof)
        results = plans(args.host, root / "packages", args.proof, args.pc / "sets8q/classic/profile.lock")
        os.rename(root, args.stage)
    print(json.dumps(dict(packages=len(index["packages"]), default=[], showcase=SHOWCASE, pc=results), ensure_ascii=True))


if __name__ == "__main__":
    main()
