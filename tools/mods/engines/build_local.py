"""Trusted local source patch -> explicitly scripted build -> signed engine candidate.

No build command is implicit. A build plan is native code with user privileges.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import zipfile
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "weave"))
import engine_patch
from .package import digest, safe_name, source, version, verify, unpack


def inspect_android(apk, apksigner, apkanalyzer):
    def invoke(*args):
        return subprocess.run(list(map(str,args)), check=True, capture_output=True, text=True, timeout=120).stdout
    signed = invoke(apksigner, "verify", "--verbose", "--print-certs", apk)
    certs = re.findall(r"Signer #\d+ certificate SHA-256 digest:\s*([0-9a-fA-F]{64})", signed)
    if len(certs) != 1: raise ValueError("android.signer")
    package = invoke(apkanalyzer, "manifest", "application-id", apk).strip()
    code = int(invoke(apkanalyzer, "manifest", "version-code", apk).strip())
    return {"applicationId": package, "versionCode": code, "apkSignerSha256": certs[0].lower()}


def _run_commands(plan, source_dir, build_dir):
    commands = plan.get("commands")
    if not isinstance(commands, list) or not commands: raise ValueError("build.commands")
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith("GIT_")}
    env["CMAKE_BUILD_PARALLEL_LEVEL"]="10"; env["MAKEFLAGS"]="-j10"
    for command in commands:
        if not isinstance(command, list) or not command or any(not isinstance(x,str) or not x for x in command):
            raise ValueError("build.argv")
        argv=[x.replace("{source}",str(source_dir)).replace("{build}",str(build_dir)) for x in command]
        # No automatic or unbounded parallelism for known build frontends.
        frontend=Path(argv[0]).name.lower().removesuffix(".exe").removesuffix(".bat")
        if frontend in ("ninja","make","gmake") and not any(x=="-j" or re.fullmatch(r"-j\d+",x) for x in argv):
            raise ValueError("build.parallel.required")
        if frontend in ("gradle","gradlew") and not any(re.fullmatch(r"--max-workers=(?:[1-9]|10)",x) for x in argv):
            raise ValueError("build.parallel.required")
        for index, token in enumerate(argv):
            if token == "-j" or token == "--parallel":
                if index+1 >= len(argv) or not argv[index+1].isdigit() or int(argv[index+1])>10 or int(argv[index+1])<1:
                    raise ValueError("build.parallel")
            if re.fullmatch(r"-j\d+",token) and not 1<=int(token[2:])<=10: raise ValueError("build.parallel")
            match=re.fullmatch(r"(?:--parallel|--max-workers)=(\d+)",token)
            if match and not 1<=int(match.group(1))<=10:raise ValueError("build.parallel")
        subprocess.run(argv,cwd=source_dir,env=env,check=True,timeout=7200)


def build(*, repo, commit, patch, patch_sha256, plan_path, key_path, output, target,
          publisher, release, abi, arch, entry, capabilities="", android_package="org.pal4.port.vkmods",
          android_cert="", apksigner=None, apkanalyzer=None, inspector=inspect_android):
    if target not in ("windows","android") or not version(release) or not version(abi): raise ValueError("build.metadata")
    source(publisher)
    output=Path(output).resolve()
    if output.exists(): raise ValueError("output.exists")
    plan=json.loads(Path(plan_path).read_text(encoding="utf-8"))
    if not isinstance(plan,dict):raise ValueError("build.plan")
    key=serialization.load_pem_private_key(Path(key_path).read_bytes(),password=None)
    if not isinstance(key,Ed25519PrivateKey):raise ValueError("native.key")
    repository=Path(repo).resolve(strict=True)
    if engine_patch._inside(output,repository):raise ValueError("output.insideSource")
    output.mkdir(parents=True)
    work=output/"source"; builddir=output/"build";builddir.mkdir()
    provenance=engine_patch.apply(repo,commit,patch,patch_sha256,work)
    _run_commands(plan,work,builddir)
    candidate=output/"candidate";candidate.mkdir()
    artifact=Path(plan["artifact"])
    if artifact.is_absolute() or ".." in artifact.parts:raise ValueError("build.artifact")
    artifact=(builddir/artifact).resolve(strict=True)
    if not artifact.is_relative_to(builddir.resolve()):raise ValueError("build.artifact")
    if target=="windows":
        if not artifact.is_dir() or arch not in ("amd64","arm64"):raise ValueError("windows.artifact")
        safe_name(entry);archive=candidate/"OpenPAL4-CustomEngine.zip"
        with zipfile.ZipFile(archive,"x",compression=zipfile.ZIP_DEFLATED) as z:
            for path in sorted(artifact.rglob("*")):
                if path.is_symlink() or (hasattr(path,"is_junction") and path.is_junction()):raise ValueError("build.link")
                if path.is_file():
                    name=path.relative_to(artifact).as_posix();safe_name(name);z.write(path,name)
        m={"platform":"windows","versionName":release,"portVersion":release,"coreVersion":release,
           "tag":"windows-v"+release,"file":archive.name,"size":archive.stat().st_size,"sha256":digest(archive.read_bytes()),
           "nativeSource":publisher,"nativeArch":arch,"nativeEntry":entry,"nativeAbi":abi,"nativeCapabilities":capabilities}
    else:
        if not artifact.is_file() or artifact.suffix.lower()!=".apk" or not apksigner or not apkanalyzer:raise ValueError("android.artifact")
        info=inspector(artifact,apksigner,apkanalyzer)
        if (info["applicationId"]!=android_package or android_package!="org.pal4.port.vkmods" or
            not re.fullmatch(r"[0-9a-f]{64}",android_cert) or info["apkSignerSha256"]!=android_cert or info["versionCode"]<=0):
            raise ValueError("android.identity")
        archive=candidate/"OpenPAL4-Android-Custom.apk";archive.write_bytes(artifact.read_bytes())
        m={"format":1,"platform":"android-system-apk","nativeSource":publisher,"versionName":release,
           "nativeAbi":abi,"file":archive.name,"size":archive.stat().st_size,"sha256":digest(archive.read_bytes()),**info}
    raw=json.dumps(m,sort_keys=True,separators=(",",":")).encode()
    signature=key.sign(raw);(candidate/"manifest.json").write_bytes(raw);(candidate/"manifest.sig").write_bytes(signature)
    public=key.public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw).hex()
    if target=="windows":
        checked=verify(raw,signature,{publisher:public})
        import tempfile
        with tempfile.TemporaryDirectory(dir=output) as tmp:unpack(archive,checked,Path(tmp))
    else:
        key.public_key().verify(signature,raw)
    receipt={"platform":target,"candidate":str(candidate),"manifest":str(candidate/"manifest.json"),
             "signature":str(candidate/"manifest.sig"),"payload":str(archive),"publisher":publisher,
             "publicKey":public,"source":provenance,"built":True,"published":False,
             "installation":"not installed"}
    (output/"receipt.json").write_text(json.dumps(receipt,indent=2),encoding="utf-8")
    return receipt


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("repo","patch","plan","key","output"):p.add_argument("--"+name,type=Path,required=True)
    for name in ("commit","patch-sha256","target","publisher","release","abi","arch","entry"):p.add_argument("--"+name,required=True)
    p.add_argument("--capabilities",default="");p.add_argument("--android-package",default="org.pal4.port.vkmods")
    p.add_argument("--android-cert",default="");p.add_argument("--apksigner");p.add_argument("--apkanalyzer")
    a=p.parse_args();args=vars(a);args["plan_path"]=args.pop("plan");args["key_path"]=args.pop("key")
    try:print(json.dumps({"ok":True,"data":build(**args)}))
    except Exception as e:print(json.dumps({"ok":False,"error":str(e)}),file=sys.stderr);return 1
    return 0
if __name__=="__main__":raise SystemExit(main())
