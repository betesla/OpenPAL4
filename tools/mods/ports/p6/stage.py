"""Compose an isolated, signed five-work test profile; no raw game data is distributed."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

WORKS = {
    "beifeng7p.dream_trial": ("色关 · 帐里人", "酒关之后的梦境，含配音、对话与战斗。"),
    "local.feast": ("花间宴", "陈州倚栏歌榭，邀客、选曲、选角与宴席演出。"),
    "beifeng7p.swordflight": ("御剑飞行", "选择大地图目的地后进入御剑航程，支持加速和跳过。"),
    "beifeng7p.first_person": ("第一人称", "点场景上方的视角按钮切换；拖动调整视线。"),
    "local.lm107_compact": ("霁月流萤 · 泳装", "两套试穿档及其完整角色资源。"),
}
TRIALS = [
    (12, "beifeng7p.dream_trial", "色关", "带好 99 壶酒，与酒仙翁交谈。"),
    (13, "local.feast", "花间宴", "点「花间宴」入席。可邀客、选曲、选角。"),
    (14, "beifeng7p.swordflight", "御剑飞行", "从出口进入大地图，选择目的地起飞。"),
]


def trial_cards():
    cards = [dict(slot=slot, owner=name, title=title, hint=hint) for slot, name, title, hint in TRIALS]
    cards.extend([
        dict(slot=10, owner="local.lm107_compact", title="霁月流萤 · 第一套", hint="使用独立试穿存档", preview="106.png"),
        dict(slot=11, owner="local.lm107_compact", title="霁月流萤 · 第二套", hint="使用独立试穿存档", preview="107.png"),
    ])
    if len({row["slot"] for row in cards}) != len(cards):
        raise ValueError("duplicate trial slot")
    return cards


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for opt in ("cli", "seed", "assets", "slots", "live", "trial", "feast", "outfit", "view"):
        p.add_argument("--" + opt, type=Path, required=True)
    a = p.parse_args()
    if a.assets.resolve() == a.seed.resolve():
        p.error("use a separate test assets directory")
    catalog = read(a.seed / "index.json")
    base = catalog["base"]
    entries = [row for row in catalog["packages"] if row["id"] == base]
    if len(entries) != 1 or entries[0]["key"] != catalog["isolatedTestSigner"]:
        p.error("expected isolated test base")
    trust = {base: entries[0]["key"]}
    dirs = (a.trial, a.feast, a.view, a.outfit)
    live = a.live
    lib = live / "library"
    packages = a.assets / "packages"
    for folder in (lib, packages):
        folder.mkdir(parents=True, exist_ok=True)
        if set(f.stem for f in folder.glob("*.p4mod")) - set(WORKS) - {base}:
            raise ValueError(f"unrelated package(s) in {folder}")
    for name in (base, *WORKS):
        filename = name + ".p4mod"
        if name == base:
            src = a.seed / "packages" / filename
        else:
            folder, = (d for d in dirs if (d / "library" / filename).is_file())
            keys = read(folder / "trust.json")
            if keys[base] != trust[base]:
                raise ValueError("mismatched base key")
            trust[name] = keys[name]
            src = folder / "library" / filename
        for folder in (lib, packages):
            shutil.copyfile(src, folder / filename)
    write(live / "trust.json", trust)
    write(live / "profile.json", dict(base=base, enabled=list(WORKS)))
    for name in (base, *WORKS):
        path = packages / (name + ".p4mod")
        result = json.loads(subprocess.check_output([a.cli, "inspect", path, live / "trust.json"]))["data"]
        sha = hashlib.sha256(path.read_bytes()).hexdigest()
        if result["id"] != name or sha != result["digest"]:
            raise ValueError(name)
        if name == base:
            if sha != entries[0]["sha256"]:
                raise ValueError("wrong base")
            continue
        title, hint = WORKS[name]
        entries.append(dict(id=name, name=title, description=hint, author="北风 · VK 试玩移植",
                            key=trust[name], version=result["version"], system=False, default=False,
                            sha256=sha, size=path.stat().st_size, type=result["role"],
                            capabilities=[], trial=name == "local.lm107_compact"))
    catalog.update(packages=entries, trialProfile=list(WORKS), trials=trial_cards())
    for filename in ("10.dat", "11.dat", "106.png", "107.png"):
        shutil.copyfile(a.seed / filename, a.assets / filename)
    for slot, *_ in TRIALS:
        filename = f"{slot}.dat"
        shutil.copyfile(a.slots / filename, a.assets / filename)
    write(a.assets / "index.json", catalog)
    applied = subprocess.run([a.cli, "apply", lib, live / "trust.json", live / "profile.json",
                              live / "profile.lock"], stdout=subprocess.PIPE)
    if applied.returncode:
        raise ValueError(applied.stdout.decode())
    write(live / "apply.json", json.loads(applied.stdout)["data"])
    print("accepted:", list(WORKS), len(read(live / "profile.lock")["resources"]), "resources")


if __name__ == "__main__":
    main()
