"""Offline CS modules and voiced dialogue from signed installed versions.

No native plugin is read as code. The portable project is rebuilt from the verified
members on every assembly. Generated scripts, voice clips and blocks stay private.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re

CS = "pal4plus.cs_scripts"
VOICE = "daoanlan.sidequest_voice_zh"
PINS = {
    CS: "e1760b3bd681ca93a2394c0cd59ad4ac444b928fb412196ea0818abe50ea5007",
    VOICE: "30dd38d497afb338c3c7004a81c05e1295c19e0a7e0137256efa9abf32eabcf5",
}


def check(v, why):
    if not v:
        raise ValueError(why)


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, ensure_ascii=False, separators=(",", ":"))
        f.write("\n")


def members(folder, name, row):
    from upstream import verify
    root = folder / name / "versions" / row["version"]
    raw = (root / "mod.json").read_bytes()
    check(sha256(raw).hexdigest() == PINS[name], "source version changed: " + name)
    verify(raw, (root / "mod.sig").read_bytes(), row["sourceKey"])
    doc = json.loads(raw)
    check(doc["id"] == name and doc["version"] == row["version"] and doc["public_key"] == row["sourceKey"],
          "publisher/version mismatch")
    seen = set()
    for item in doc["files"]:
        member = item["path"]
        key = member.lower()
        target = root / member
        check(key not in seen and not target.is_symlink() and target.resolve().is_relative_to(root.resolve()),
              "invalid installed member")
        seen.add(key)
        data = target.read_bytes()
        check(len(data) == item["size"] and sha256(data).hexdigest() == item["sha256"], "member drift: " + member)
        if key.startswith("gamedata/"):
            yield key[9:], data


def scripts(files, project, resources):
    modules = {f"m{i:02}" for i in range(1, 21)} | {f"q{i:02}" for i in range(1, 15)}
    modules.update({"script", "worldmap", "music"})
    (project / "content/modules").mkdir(parents=True)
    for key, data in files:
        match = re.fullmatch(r"editdata/script/([a-z0-9]+)\.cs", key)
        check(match and match[1] in modules, "unexpected script member " + key)
        stem = match[1]
        modules.remove(stem)
        # Music.cs is the author's text-only scenario logic, not a soundtrack.
        text = data.decode("gbk").replace("\r\n", "\n")
        check("\0" not in text, "embedded NUL")
        filename = "content/modules/" + stem + ".as"
        (project / filename).write_bytes(text.encode("utf-8"))
        resources["vfs/script-source/" + stem + ".as"] = filename
    check(not modules, "script set is incomplete")


def word(text):
    return re.sub(r"[ \n\r\t]+", " ", text).strip(" ")


# The recording log identifies the performer. Dialogue dispatch sees the name
# printed on screen, which can be abbreviated or intentionally concealed.
# These edition-specific keys are checked against the pinned script release.
DISPLAY_NAMES = {
    "49211": ("云天河", "天河"),
    "49635": ("小葵", "？？"),
    **{key: ("景阳", "？？") for key in ("49652","49653","49655","49656","49657")},
    "49749": ("道臻", "？？"),
}


def voice_lines(data, ids):
    records = []
    for raw in data.decode("utf-8-sig").splitlines():
        if not raw or raw.startswith("#"):
            continue
        code, text, prior, actor, _ = raw.split("\t", 4)
        words, prev, who = (word(bytes.fromhex(s).decode("gbk")) for s in (text, prior, actor))
        check(who and words and (code == "0" or code in ids), "unresolved dialogue")
        if code in DISPLAY_NAMES:
            expected, display = DISPLAY_NAMES[code]
            check(who == expected, "speaker credit changed")
            who = display
        records.append((code, words, prev, who))
    check(len(records) == 804 and Counter(r[0] for r in records) == Counter(list(ids) + ["0"] * 12),
          "incomplete voice table")
    frequency = Counter(r[1] for r in records)
    lines = []
    used = set()
    for code, text, prev, who in records:
        # Repeated words (including ellipses) must not steal a neighbouring line.
        # Speaker in the author table is a person, not a portrait file name.
        row = {"text": text, "character": who}
        if frequency[text] > 1:
            check(prev, "ambiguous dialogue without preceding line")
            row["previous"] = prev
        rule = tuple(row.items())
        check(rule not in used, "ambiguous speaker and dialogue history")
        used.add(rule)
        if code == "0":
            row["silence"] = True
        else:
            row["voice"] = code
        lines.append(row)
    return lines


def voices(files, project, resources, store):
    table = None
    ids = set()
    store.mkdir(parents=True, exist_ok=True)
    for key, data in files:
        if key == "dialogue_voice/pal4_sidequest_voice.tsv":
            table = data
            continue
        m = re.fullmatch(r"palsound/([0-9]+)\.mp3", key)
        check(m and 0 < len(data) <= 4 << 20, "unexpected dialogue member " + key)
        ids.add(m[1])
        block = sha256(data).hexdigest()
        path = store / block
        if not path.exists():
            with path.open("xb") as f:
                f.write(data)
        check(not path.is_symlink() and path.read_bytes() == data, "block mismatch")
        filename = "content/clips/" + m[1] + ".json"
        write(project / filename, dict(schema=1, size=len(data), chunkSize=4 << 20, chunks=[block]))
        resources["stream/" + key] = filename
    check(table and len(ids) == 792, "expected 792 recorded lines")
    write(project / "content/lines.json", dict(format=1, finish=True, dedupMs=800, lines=voice_lines(table, ids)))
    resources["media/voices/sidequests"] = "content/lines.json"


def editions(folder, out, upstream, selected=(CS, VOICE)):
    for name in selected:
        row = upstream[name]
        capabilities = ["vk.resource.overlay@1"]
        files = members(folder, name, row)
        project = out / "projects" / name
        resources = {}
        if name == CS:
            capabilities.extend(["vk.story.module@1", "vk.save.branch@1"])
            scripts(files, project, resources)
        elif name == VOICE:
            capabilities.append("vk.voice.route@1")
            voices(files, project, resources, out / "store")
        else:
            raise ValueError("unknown converter")
        spec = dict(format=1, role="extension", hostApi="^1.0.0", resources=resources,
                    id=name, requires={"capabilities": capabilities})
        for field in ("name", "version", "author", "description"):
            spec[field] = row[field]
        write(project / "mod.json", spec)
        yield name, project, row


if __name__ == "__main__":
    import sys
    library = Path(__file__).resolve().parents[1]
    sys.path.insert(0, str(library))
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("packages", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--only", choices=PINS, nargs="+")
    args = p.parse_args()
    check(not args.out.exists() and not args.out.resolve().is_relative_to(library.parents[2]), "fresh private output required")
    catalog = json.loads((library / "sources.json").read_bytes())["entries"]
    for key, project, row in editions(args.packages, args.out, catalog, args.only or PINS):
        print(key, row["version"], row["author"], len(json.loads((project / "mod.json").read_bytes())["resources"]))
