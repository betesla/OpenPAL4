"""Freeze private P8 host artifacts first, then prove that playtests did not mutate them."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[4]


def fingerprint(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()


def freeze(a):
    if a.out.exists() or a.out.is_relative_to(ROOT):
        raise ValueError("freeze requires a new, external directory")
    if fingerprint(a.bridge)!=fingerprint(a.player.with_name("pal4_combat_host.dll")):
        raise ValueError("PC player was not staged with this bridge")
    sources={"windows/"+p.name:p for p in (a.player,a.bridge,a.host)}
    # Resource loading uses the executable directory, not the process PATH.
    # Pin only the deployable player companions, never arbitrary DLLs or dumps.
    if getattr(a, "windows_runtime", False):
        for filename in ("atomic_basic.vert.spv", "atomic_basic.frag.spv", "combat_oldtv.frag.spv",
                         "scene_blur.frag.spv", "scene_invert.frag.spv", "SDL2.dll", "SDL2_mixer.dll",
                         "libmpv-2.dll", "libxmp.dll", "shaderc_shared.dll", "SPIRV-Tools-shared.dll"):
            source = a.player.with_name(filename)
            if source.is_symlink() or not source.is_file():
                raise ValueError("missing deployed player dependency: " + filename)
            sources["windows/" + filename] = source
    sources.update({"android/base.apk":a.apk,"android/pal4_mod":a.native,"author/sdk.zip":a.sdk,
                    "author/functions.json":a.catalog,"author/compatibility.json":a.compatibility})
    for name in ("capabilities.json","pal4.h","pal4.d.ts"):
        sources["author/"+name]=a.bindings/name
    with zipfile.ZipFile(a.sdk) as sdk:
        for name in ("build.py","capability_hints.py","compile.cjs","capability_sdk.cjs","wasm.py","sign.cjs"):
            if sdk.read("tools/"+name)!=(ROOT/"tools/mods"/name).read_bytes():
                raise ValueError("SDK source drift: "+name)
    with zipfile.ZipFile(a.apk) as apk:
        if any(n.startswith("assets/mods/packages/") and not n.endswith("/pal4.base.p4mod") for n in apk.namelist()):
            raise ValueError("APK contains non-base works")
        index=json.loads(apk.read("assets/mods/index.json"))
        if len(index["packages"])!=1 or index.get("trials"):
            raise ValueError("not a clean APK")
        prefix="lib/"+a.abi+"/libpal4_"
        native={n:hashlib.sha256(apk.read(n)).hexdigest() for n in apk.namelist()
                if n.startswith(prefix) and n.endswith(".so")}
        if not all(prefix+s+".so" in native for s in ("android","launcher","combat_host")):
            raise ValueError("missing player/launcher libraries")
    for name,path in sources.items():
        dest=a.out/name
        dest.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(path,dest)
    records={key:dict(path=str(path),sha256=fingerprint(path)) for key,path in sources.items()}
    (a.out/"seal.json").write_text(json.dumps(dict(files=records,native=native,abi=a.abi),indent=2),encoding="utf8")
    verify(a)


def audit_archive(a):
    """After a later rebuild, authenticate the old copies, not the new build paths."""
    data = (a.out / "seal.json").read_bytes()
    if hashlib.sha256(data).hexdigest() != a.seal_sha256:
        raise ValueError("archive receipt does not match the recorded seal")
    seal = json.loads(data)
    for name, row in seal["files"].items():
        item = a.out / name
        if (not item.is_file() or item.is_symlink() or item.resolve() != item
                or not item.is_relative_to(a.out) or fingerprint(item) != row["sha256"]):
            raise ValueError("different archived artifact: " + name)
    print("verified", len(seal["files"]), "archived copies only; build paths not checked")
    print("archive seal", a.seal_sha256)


def verify(a):
    seal=json.loads((a.out/"seal.json").read_bytes())
    for name,row in seal["files"].items():
        if fingerprint(Path(row["path"]))!=row["sha256"] or fingerprint(a.out/name)!=row["sha256"]:
            raise ValueError("changed after freeze: "+name)
    print("verified",len(seal["files"]),"artifacts;",len(seal["native"]),"Android libraries")
    print("seal",fingerprint(a.out/"seal.json"))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(dest="action",required=True)
    archived = sub.add_parser("audit-archive", help="Compare old copies to an independently recorded seal after new builds")
    archived.add_argument("--out", required=True, type=lambda x: Path(x).resolve())
    archived.add_argument("--seal-sha256", required=True)
    archived.set_defaults(run=audit_archive)
    for action in (freeze,verify):
        cmd=sub.add_parser(action.__name__)
        for arg in (["out"] if action==verify else
                    ["out","player","host","bridge","apk","sdk","catalog","native","bindings","compatibility"]):
            cmd.add_argument("--"+arg,required=True,type=lambda x:Path(x).resolve())
        if action==freeze:
            cmd.add_argument("--windows-runtime",action="store_true",
                              help="Include deployed shaders and Windows DLLs for direct isolated replay")
            cmd.add_argument("--abi",choices=["arm64-v8a","x86_64"],default="arm64-v8a")
        cmd.set_defaults(run=action)
    args=parser.parse_args()
    args.run(args)
