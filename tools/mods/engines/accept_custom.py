"""P1.8 independent C++ patch/build/health/rollback acceptance (Windows)."""
import argparse
import hashlib
import json
import platform
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PrivateFormat, NoEncryption
from .build_local import build
from . import EngineStore

SOURCE = r'''#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
static constexpr int identity = 0;
int main(int argc,char** argv) {
    if(argc==2 && std::string(argv[1])=="--identity") { std::cout<<identity; return 0; }
    bool health=false;
    for(int i=1;i<argc;++i) if(std::string(argv[i])=="--pal4-engine-health") health=true;
    if(!health) return 2;
    const char* lock=std::getenv("PAL4_ENGINE_LOCK");
    const char* receipt=std::getenv("PAL4_ENGINE_RECEIPT");
    const char* challenge=std::getenv("PAL4_ENGINE_CHALLENGE");
    const char* slot=std::getenv("PAL4_ENGINE_SLOT");
    const char* hash=std::getenv("PAL4_ENGINE_LOCK_SHA256");
    if(!lock || !receipt || !challenge || !slot || !hash || !std::ifstream(lock)) return 3;
    const std::string suffix=std::string(":")+slot+":"+hash;
    const std::string c(challenge);
    if(c.size()!=64+suffix.size() || c.substr(64)!=suffix || (identity!=1 && identity!=2)) return 4;
    std::ofstream out(receipt,std::ios::binary);out<<c;out.close();return out?0:5;
}
'''


def git(repo,*args):
    return subprocess.run(["git","-C",str(repo),*args],check=True,capture_output=True).stdout


def run(output, compiler):
    output=Path(output).resolve();compiler=Path(compiler).resolve(strict=True)
    if output.exists():raise ValueError("output already exists")
    if sys.platform!="win32":raise ValueError("Windows EngineStore acceptance required")
    output.mkdir(parents=True)
    repo=output/"sample-source";repo.mkdir();git(repo,"init","-q")
    git(repo,"config","user.name","Local acceptance");git(repo,"config","user.email","local@example.invalid")
    src=repo/"engine.cpp";src.write_text(SOURCE,encoding="utf-8",newline="\n")
    git(repo,"add","engine.cpp");git(repo,"commit","-qm","isolated acceptance baseline")
    commit=git(repo,"rev-parse","HEAD").decode().strip();patches=[]
    for identity in (1,2):
        src.write_text(SOURCE.replace("identity = 0",f"identity = {identity}"),encoding="utf-8",newline="\n")
        patch=output/f"change-{identity}.patch";patch.write_bytes(git(repo,"diff","--binary"));patches.append(patch)
        git(repo,"checkout","--","engine.cpp")
    if patches[0].read_bytes()==patches[1].read_bytes():raise RuntimeError("patches must differ")
    key=Ed25519PrivateKey.generate();private=output/"private-key.pem"
    private.write_bytes(key.private_bytes(Encoding.PEM,PrivateFormat.PKCS8,NoEncryption()))
    # g++ is a single compiler invocation per version; no -j, no main project.
    # Copy Cygwin runtime only if the explicit compiler lives in its bin folder.
    runtime=compiler.parent/"cygwin1.dll"
    copy_runtime="import pathlib,shutil,sys;p=pathlib.Path(sys.argv[1]);p.mkdir();s=pathlib.Path(sys.argv[2]);shutil.copyfile(s,p/s.name) if s.is_file() else None"
    commands=[[sys.executable,"-c",copy_runtime,"{build}/bundle",str(runtime)],
              [str(compiler),"-std=c++20","-O0","-g0","-static-libstdc++","-static-libgcc",
               "-o","{build}/bundle/engine.exe","{source}/engine.cpp"]]
    plan=output/"plan.json";plan.write_text(json.dumps({"commands":commands,"artifact":"bundle"}),encoding="utf-8")
    results=[];binaries=[];identities=[]
    for i,patch in enumerate(patches,1):
        result=build(repo=repo,commit=commit,patch=patch,patch_sha256=hashlib.sha256(patch.read_bytes()).hexdigest(),
            plan_path=plan,key_path=private,output=output/f"build-{i}",target="windows",publisher="local/source-test",
            release=f"1.0.{i}",abi="1.0.0",arch=platform.machine().lower(),entry="engine.exe")
        binary=output/f"build-{i}"/"build"/"bundle"/"engine.exe"
        binary_hash=hashlib.sha256(binary.read_bytes()).hexdigest()
        identity=subprocess.run([str(binary),"--identity"],capture_output=True,check=True,text=True,timeout=15).stdout.strip()
        if identity!=str(i):raise RuntimeError("compiled source identity mismatch")
        results.append(result);binaries.append(binary_hash);identities.append(identity)
        print(f"patch {i}: compiled identity {identity}",flush=True)
    if binaries[0]==binaries[1]:raise RuntimeError("executables unexpectedly identical")
    store=EngineStore(output/"manager");store.trust("local/source-test",results[0]["publicKey"],accept_native=True)
    slots=[store.install(x["manifest"],x["signature"]) for x in results]
    lock=output/"profile.lock";lock.write_text(json.dumps({"format":1,"hostApi":"1.0.0","base":"base","packages":{"base":{}},"capabilities":[]}),encoding="utf-8")
    first=store.activate(slots[0],lock,timeout=30);print("first health accepted",flush=True)
    second=store.activate(slots[1],lock,timeout=30);print("second health accepted",flush=True)
    restored=store.rollback()
    if restored!=first or store.status()["active"]!=first:raise RuntimeError("rollback mismatch")
    # Assert installed ZIP entries are the compiled bytes, not merely the source
    # build paths or independently altered metadata.
    for i,slot in enumerate(slots):
        with zipfile.ZipFile(store.slots/slot/"payload.zip") as archive:
            if hashlib.sha256(archive.read("engine.exe")).hexdigest()!=binaries[i]:raise RuntimeError("installed binary mismatch")
    report={"commit":commit,"compiler":str(compiler),"patches":[hashlib.sha256(p.read_bytes()).hexdigest() for p in patches],
            "binarySha256":binaries,"runtimeIdentity":identities,"slots":slots,"first":first,"second":second,
            "rollback":restored,"distinctExecutables":True,"healthValidated":True,"serialCompileJobs":1,
            "scope":"synthetic isolated C++ program; no game project or Android installation"}
    (output/"acceptance.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    return report


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--output",type=Path,required=True);p.add_argument("--compiler",type=Path,required=True)
    a=p.parse_args()
    try:print(json.dumps(run(a.output,a.compiler)))
    except (ValueError,OSError,RuntimeError,subprocess.SubprocessError) as e:print(json.dumps({"error":str(e)}),file=sys.stderr);return 1
    return 0
if __name__=="__main__":raise SystemExit(main())
