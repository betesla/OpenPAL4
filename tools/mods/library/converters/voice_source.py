"""Offline PAL4Mods source inspection. Never import, extract, play or fetch a DLL/audio file."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import stat
from zipfile import ZipFile

from converters.installed import check
from upstream import verify

SOUND = "dbqw.sound_balance"
NPC = "dbqw.voice_embed"
REGISTER = Path(__file__).resolve().parents[1] / "sources.json"


def pairs(items):
    obj = dict(items)
    check(len(obj) == len(items), "ambiguous publisher metadata")
    return obj


def document(raw):
    return json.loads(raw, object_pairs_hook=pairs)


def regular(path):
    check(path.is_file() and not path.is_symlink() and path.absolute() == path.resolve(),
          "local ordinary file required: " + path.name)
    return path


def small(path, limit=4 << 20):
    check(0 < regular(path).stat().st_size <= limit, "invalid metadata size")
    return path.read_bytes()


def listing(cache, name):
    """Never infer the original key from the input ZIP or the detached feed."""
    check(name in (SOUND, NPC), "unknown recording edition")
    inventory = document(small(REGISTER))
    def pinned(file):
        raw = small(cache / file)
        check(hashlib.sha256(raw).hexdigest() == inventory["sources"][file], "catalog pin mismatch: " + file)
        return document(raw)
    author, = [x for x in pinned("catalog.json")["authors"] if x["id"] == "dbqw"]
    item, = [x for x in pinned("author-dbqw.json")["entries"] if x["id"] == name]
    entry = inventory["entries"][name]
    check(entry["publisher"] == author["id"] and name.startswith(tuple(author["prefixes"])) and
          entry["version"] == item["version"] and entry["feed"] == item["update_url"] and
          0 < item["size"] <= 1 << 30, "different registered edition")
    return dict(entry, id=name, sourceKey=author["public_key"], publisherName=author["name"],
                homepage=item["homepage"], size=item["size"])


def release(cache, name, row):
    raw = small(cache / (name + ".feed.json"))
    verify(raw, small(cache / (name + ".feed.sig"), 64), row["sourceKey"])
    feed = document(raw)
    check(feed["schema"] == 1 and feed["id"] == name and feed["version"] == row["version"] and
          feed["public_key"] == row["sourceKey"] and feed["size"] == row["size"] and
          re.fullmatch("[0-9A-Fa-f]{64}", feed["sha256"]), "different publisher release")
    digest = hashlib.sha256(raw).hexdigest()
    if not row.get("unverified"):
        check(row["sha256"].lower() == feed["sha256"].lower() and row["feedSha256"] == digest,
              "release differs from pinned feed")
    return dict(row, unverified=False, sha256=feed["sha256"].lower(), feedSha256=digest,
                author=feed["author"], name=feed["name"], description=feed["description"])


def safe_name(name):
    check(isinstance(name, str) and 0 < len(name) <= 384 and "\\" not in name and ":" not in name and
          not any(ord(c) < 32 for c in name) and
          all(x and not x.endswith((".", " ")) for x in name.split("/")), "bad publisher path")


def members(archive, name, row, report):
    check(regular(archive).stat().st_size == row["size"], "unexpected release size")
    with archive.open("rb") as file:
        digest = hashlib.file_digest(file, "sha256").hexdigest()
        if not row.get("unverified"):
            check(digest == row["sha256"].lower(), "wrong release digest")
        with ZipFile(file) as z:
            names = set()
            check(len(z.filelist) <= 16384 and sum(v.file_size for v in z.filelist) <= 2 << 30,
                  "archive budget exceeded")
            seen = set()
            for v in z.filelist:
                safe_name(v.filename.removesuffix("/"))
                check(v.orig_filename == v.filename and not v.flag_bits & 1 and
                      not stat.S_ISLNK(v.external_attr >> 16) and v.filename.casefold() not in seen and
                      v.file_size <= 64 << 20, "unsafe or duplicate publisher member")
                seen.add(v.filename.casefold())
                if not v.is_dir():
                    names.add(v.filename)
            roots = [n[:-8] for n in names if n == "mod.json" or n.endswith("/mod.json")]
            check(len(roots) == 1 and roots[0] + "mod.sig" in names, "expected one signed package")
            root, = roots
            names.remove(root + "mod.json")
            names.remove(root + "mod.sig")
            check(z.getinfo(root + "mod.json").file_size <= 8 << 20 and
                  z.getinfo(root + "mod.sig").file_size == 64, "invalid publisher manifest")
            raw = z.read(root + "mod.json")
            verify(raw, z.read(root + "mod.sig"), row["sourceKey"])
            doc = document(raw)
            check(doc["id"] == name and doc["version"] == row["version"] and
                  doc["public_key"] == row["sourceKey"], "wrong signed edition")
            files = doc["files"]
            check(isinstance(files, list) and files and len(files) == len(names), "unsigned or missing members")
            for member in files:
                path = member["path"]
                safe_name(path)
                check(root + path in names, "missing or duplicate signed member")
                names.remove(root + path)
                check(type(member["size"]) is int and member["size"] == z.getinfo(root + path).file_size and
                      re.fullmatch("[0-9a-f]{64}", member["sha256"]), "invalid signed member")
            for member in files:
                path = member["path"]
                data = z.read(root + path)
                check(hashlib.sha256(data).hexdigest() == member["sha256"], "member digest mismatch: " + path)
                yield path.lower(), data
            report.update(id=name, version=row["version"], publisher=row["publisher"], author=row["author"],
                          signedAuthor=doc.get("author"), sourceKey=row["sourceKey"], zipSha256=digest,
                          manifestSha256=hashlib.sha256(raw).hexdigest(), feedSha256=row.get("feedSha256"),
                          verifiedRelease=not row.get("unverified"), converted=False)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("id", choices=[SOUND, NPC])
    p.add_argument("--catalog", required=True, type=Path)
    p.add_argument("--zip", required=True, type=Path)
    p.add_argument("--feed-dir", type=Path, help="additional detached release verification")
    a = p.parse_args()
    row = listing(a.catalog, a.id)
    if a.feed_dir:
        row = release(a.feed_dir, a.id, row)
    info = {}
    counts = Counter()
    tables = []
    for name, data in members(a.zip, a.id, row, info):
        ext = Path(name).suffix
        counts[ext] += 1
        if ext in (".txt", ".tsv", ".csv", ".json", ".ini", ".db") and len(tables) < 32:
            tables.append(name)
    info.update(counts=counts, possibleIndexes=tables, action="source inspection only")
    print(json.dumps(info, ensure_ascii=True, indent=2))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        raise SystemExit("Rejected original source: " + type(error).__name__ + ": " + str(error)) from error
