"""Check conversion and upstream identity separately from the new release signature."""
import hashlib,json
from .restore import ID,digest,need

PIN="728e5c549e104ffa050ef966bed70761aaa7c952ca49ce599299944156efb9ab"
SHEET_PIN="b1c04675671c68cb0e1d003c99b9cdfffc6cf5ac8534b702354ff6aad862f654"
FIELD_PIN="7c96c7c6bb25198c5de37a4b03f9b850ebdc729bb5905beff2ece503318b6d55"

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
    project=path/"projects"/ID
    files={}
    for p in project.rglob("*"):
        need(not p.is_symlink() and p.resolve().is_relative_to(project.resolve()),"project path")
        if p.is_file():files[p.relative_to(project).as_posix()]=digest(p.read_bytes())
    need(files==receipt["files"] and digest(json.dumps(files,sort_keys=True).encode()) in (PIN,FIELD_PIN,SHEET_PIN),"changed project")
    for k,value in json.loads((project/"mod.json").read_bytes())["resources"].items():
        if not k.startswith("stream/"):continue
        stream=json.loads((project/value).read_bytes())
        remaining=stream["size"]
        for name in stream["chunks"]:
            block=path/"store"/name
            need(not block.is_symlink() and block.stat().st_size==min(remaining,stream["chunkSize"]),"block size")
            with block.open("rb") as f:need(hashlib.file_digest(f,"sha256").hexdigest()==name,"block drift")
            remaining-=block.stat().st_size
        need(remaining==0,"incomplete")
    return ID,project,release
