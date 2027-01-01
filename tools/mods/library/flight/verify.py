"""Check conversion and upstream identity separately from the new release signature."""
import hashlib,json
from .restore import ID,digest,need,SOURCE

PIN="c10ffe08b37b2356a677a8202eb6db48c486d6f11d8273bc7ce16bded0c1ed96"

def edition(path,upstream):
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec,utils
    release=upstream[ID]
    raw=(path/"upstream.json").read_bytes()
    signature=(path/"upstream.sig").read_bytes()
    key=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(release["sourceKey"]))
    need(len(signature)==64,"signature length")
    key.verify(utils.encode_dss_signature(int.from_bytes(signature[:32],"big"),
                int.from_bytes(signature[32:],"big")),raw,ec.ECDSA(hashes.SHA256()))
    original=json.loads(raw)
    need(original["id"]==ID and all(original[k]==release[k] for k in ("author","version")),"source drift")
    receipt=json.loads((path/"receipt.json").read_bytes())
    need(receipt["sha256"]==release["sha256"],"archive drift")
    need(receipt["source"]==SOURCE,"source archive drift")
    project=path/"projects"/ID
    files={}
    for p in project.rglob("*"):
        need(not p.is_symlink() and p.resolve().is_relative_to(project.resolve()),"project path")
        if p.is_file():files[p.relative_to(project).as_posix()]=digest(p.read_bytes())
    need(files==receipt["files"] and digest(json.dumps(files,sort_keys=True).encode())==PIN,"changed project")
    return ID,project,release
