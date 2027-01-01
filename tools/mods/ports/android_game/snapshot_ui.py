"""Snapshot local PC player UI for private parity tests (not an official distribution)."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def snapshot(source, output):
    if output.is_relative_to(source) or output.is_relative_to(Path(__file__).resolve().parents[4]):
        raise ValueError("Use a new, private staging root")
    files = json.loads((source/"deployment.json").read_bytes())["members"]
    out = output/"ui"
    out.mkdir(parents=True)
    current, changes = {}, {}
    for name, listed in files.items():
        src = source/name
        if (src.is_symlink() or not src.resolve().is_relative_to(source) or
                not (out/name).resolve().is_relative_to(out)):
            raise ValueError(name)
        dst = out/name
        dst.parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(src,dst)
        actual = digest(dst)
        if digest(src) != actual:
            raise ValueError("PC UI changed during snapshot: "+name)
        current[name]=actual
        if listed!=actual:
            changes[name]=dict(listed=listed,local=actual)
    # Never replace the PC deployment manifest or claim this is an official UI.
    doc = dict(format=1,source="private-pc-runtime-snapshot",members=current)
    (out/"deployment.json").write_text(json.dumps(doc,indent=2),encoding="utf8")
    report = dict(sourceManifest=digest(source/"deployment.json"),localManifest=digest(out/"deployment.json"),
                  differences=changes)
    (output/"changes.json").write_text(json.dumps(report,indent=2),encoding="utf8")
    print(len(current),"local files;",len(changes),"differ from the earlier deployment index")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path)
    parser.add_argument("destination",type=Path)
    args=parser.parse_args()
    snapshot(args.source.resolve(),args.destination.resolve())
