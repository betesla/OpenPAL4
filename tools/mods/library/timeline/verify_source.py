"""Release assembly gate: pinned transformation, credit and all source members."""
import json
import hashlib
from .restore import ID, load, require, verify, sha

PROJECT = "84206d701e986cbbe5e6e85c065de7bed2cdc4aff4d4713a0dd6a1c614ee4db0"

def edition(path, upstream):
    release=upstream[ID]
    raw=(path/"upstream.json").read_bytes()
    verify(release,raw,(path/"upstream.sig").read_bytes())
    receipt=load((path/"timeline.json").read_bytes())
    require(receipt["source"]==release and receipt["manifest"]==sha(raw),"timeline upstream changed")
    root=path/"projects"/ID
    files={}
    for item in root.rglob("*"):
        require(not item.is_symlink() and item.resolve().is_relative_to(root.resolve()),"timeline external file")
        if item.is_file():
            with item.open("rb") as f:
                files[item.relative_to(root).as_posix()]=hashlib.file_digest(f,"sha256").hexdigest()
    require(files==receipt["files"] and sha(json.dumps(files,sort_keys=True).encode())==PROJECT,
            "timeline package changed: review and repin before publishing")
    return ID,root,release
