"""End-to-end PC manager test, reading a trusted private five-work fixture."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"manager"))
from manager import Manager
from trials import choices, prepare, preview


def run(a):
    a.out.mkdir(parents=True)
    manager = Manager(a.out/"manager", a.host)
    trust = json.loads((a.profile/"trust.json").read_bytes())
    profile = json.loads((a.profile/"profile.json").read_bytes())
    authors, files = {}, []
    for package, key in trust.items():
        author = package.split(".")[0]
        if authors.setdefault(author,key) != key:
            raise ValueError("fixture must have one author per prefix")
        files.append(dict(id=package,author=author,path=a.profile/"library"/(package+".p4mod"),store=a.store))
    for author,key in authors.items():
        manager.trust_author(author,author+".",key)
    manager.install_batch(files,approved_authors=list(authors),validate_profile=profile)
    base = manager.preview(dict(base=profile["base"],enabled=[]))
    original = manager.activate(base)
    candidate = manager.preview(profile)
    result = manager.activate(candidate)
    expected = json.loads((a.profile/"apply.json").read_bytes())["lockSha256"]
    if result["lockSha256"] != expected or result["runtimeLoaded"]:
        raise ValueError("unexpected installed profile")
    root = Path(candidate["root"])
    entries = choices(a.host,root)
    images = 0
    seeds = []
    for i,row in enumerate(entries):
        branch = a.out / f"branch-{i}"
        prepare(a.host,root,row["package"],row["id"],branch)
        data = (branch/"save/0.dat").read_bytes()
        if data != (a.profile/f"seed-{i}.dat").read_bytes():
            raise ValueError("private trial bytes differ")
        seeds.append(hashlib.sha256(data).hexdigest())
        if row.get("preview"):
            preview(a.host,root,row["package"],row["id"],branch/"preview.png")
            images += 1
    if len(entries)!=5 or images!=2 or len(set(seeds))!=5:
        raise ValueError("missing test entries")
    if manager.rollback()["planned"] != original["planned"] or manager.rollback()["planned"] != result["planned"]:
        raise ValueError("profile not restored")
    result.update(seeds=seeds,previews=images,rollback=True)
    (a.out/"receipt.json").write_text(json.dumps(result,indent=2))
    print("PASS PC installation, private branches, previews and rollback",expected)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("host","profile","store","out"):
        p.add_argument("--"+key,type=lambda s:Path(s).resolve(),required=True)
    run(p.parse_args())
