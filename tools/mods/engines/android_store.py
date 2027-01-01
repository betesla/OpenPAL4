"""Local Android APK candidate catalogue; system owns installation and upgrades."""
import json
from pathlib import Path
import re
import shutil
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
from .package import digest, obj, require, source
from . import atomic, read


class AndroidStore:
    def __init__(self, root): self.root=Path(root).resolve()
    def trust(self, publisher, key, *, accept_native=False):
        require(accept_native is True, "native.consent");source(publisher)
        require(isinstance(key,str) and re.fullmatch(r"[0-9a-f]{64}",key),"native.key")
        self.root.mkdir(parents=True,exist_ok=True);path=self.root/"trust.json";keys=read(path,{})
        require(keys.get(publisher,key)==key,"native.keyChanged");keys[publisher]=key;atomic(path,keys)
    def install(self, manifest, signature):
        manifest=Path(manifest);raw=manifest.read_bytes();require(len(raw)<=4096,"manifest.size")
        m=obj(raw);publisher=source(m.get("nativeSource"));keys=read(self.root/"trust.json",{})
        require(publisher in keys,"native.untrusted")
        Ed25519PublicKey.from_public_bytes(bytes.fromhex(keys[publisher])).verify(Path(signature).read_bytes(),raw)
        require(m.get("platform")=="android-system-apk" and m.get("applicationId")=="org.pal4.port.vkmods", "android.identity")
        require(isinstance(m.get("apkSignerSha256"),str) and re.fullmatch(r"[0-9a-f]{64}",m["apkSignerSha256"]),"android.signer")
        require(type(m.get("versionCode")) is int and 0<m["versionCode"]<=2100000000,"android.version")
        require(m.get("file")=="OpenPAL4-Android-Custom.apk", "android.file")
        apk=manifest.parent/m["file"];data=apk.read_bytes()
        require(len(data)==m.get("size") and digest(data)==m.get("sha256"),"android.integrity")
        slot=digest(raw);dest=self.root/"candidates"/slot;dest.mkdir(parents=True,exist_ok=False)
        try:
            (dest/"manifest.json").write_bytes(raw);(dest/"manifest.sig").write_bytes(Path(signature).read_bytes());(dest/m["file"]).write_bytes(data)
        except Exception:
            shutil.rmtree(dest);raise
        return {"slot":slot,"apk":str(dest/m["file"]),"installed":False,"systemConfirmationRequired":True}
