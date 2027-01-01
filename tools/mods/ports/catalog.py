"""Freeze the publisher's 13 feeds, not the manager's aggregate catalog."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

REV = "007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22"
SOURCE = "https://gitee.com/betesla/pal4plus-mods/raw/host-v2/"


def collect(repo):
    def read(name):
        return json.loads(subprocess.check_output(["git", "-C", repo, "show", REV + ":" + name]))
    author = read("author-catalog.json")
    records = {}
    for row in author["entries"]:
        key = row["id"]
        path = "feeds/" + key + "/update.json"
        if row["update_url"] != SOURCE + path or key in records:
            raise ValueError(key)
        feed = read(path)
        if feed["author"] != "北风7P" or any(feed[k] != row[k] for k in ("version", "id", "size")):
            raise ValueError("feed mismatch: " + key)
        records[key] = {k: feed[k] for k in ("version", "name", "size", "sha256")}
    if len(records) != 13:
        raise ValueError("baseline changed")
    return {"revision": REV, "entries": records}


def verify_archive(path, key):
    row = json.loads(Path(__file__).with_name("sources.json").read_bytes())["entries"][key]
    with path.open("rb") as stream:
        if path.stat().st_size != row["size"] or hashlib.file_digest(stream, "sha256").hexdigest() != row["sha256"]:
            raise ValueError("Unexpected RW release for " + key)
    return row


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    catalog = collect(args.repo)
    dest = Path(__file__).with_name("sources.json")
    if args.write:
        dest.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    if json.loads(dest.read_bytes()) != catalog:
        raise ValueError("author-catalog.json or a feed differs from the snapshot")
    print("PASS", REV, len(catalog["entries"]), "publisher entries")
