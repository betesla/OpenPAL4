"""Rebuild the real package reader in the private MinGW probe, without re-signing."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(ROOT/"tools/mods"))
import native_surface as surface


def run(*args):
    output=subprocess.check_output(args,stderr=subprocess.STDOUT)
    return output.decode("utf-8","replace")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("build","surface","fixture"):
        parser.add_argument(name,type=Path)
    parser.add_argument("--jobs",type=int,default=2,choices=range(1,11))
    args=parser.parse_args()
    build=args.build.resolve(strict=True)
    artifact=args.fixture/"active/library/probe.first.p4mod"
    digest=hashlib.sha256(artifact.read_bytes()).hexdigest()
    cache=(build/"CMakeCache.txt").read_text()
    if "CMAKE_HOME_DIRECTORY:INTERNAL="+(ROOT/"game/core/mods").as_posix() not in cache or \
            any(s.startswith("CMAKE_PROJECT_INCLUDE:") and s.split("=",1)[1] for s in cache.splitlines()):
        raise RuntimeError("Use a standalone probe build without other project overrides")
    name="core/resources/package.cpp"
    path="game/"+name
    before=(ROOT/path).read_bytes()
    decl=b"void PackageMemberStream::Seek(std::uint64_t position){"
    if before.count(decl)!=1:raise RuntimeError("Update the test for the new reader declaration")
    # Shift the definition, rename its parameter, and emit a marker inside the
    # original body. This proves the rebuilt object ran AFTER the signed hook.
    modified=b'#include <cstdio>\n'+before.replace(decl,
        b'\n\nvoid PackageMemberStream::Seek(std::uint64_t offset){auto position=offset;'
        b'if(position==71348)std::puts("REBUILT-BODY-71348");')
    baseline=json.loads((args.surface/"functions.json").read_bytes())
    original,=[r for r in baseline["functions"] if r["source"]==path and "::Seek(" in r["signature"]
               and "PackageMemberStream::" in r["signature"]]
    frames=None
    if "frame" in original:
        tables=({}, {}, set())
        header="game/core/resources/package.h"
        raw=(ROOT/header).read_bytes()
        make=lambda code,name:surface.Frames(code,name,*tables)
        if baseline.get("openAbi")==2:
            from weave.open_frames import OpenFrames, Types
            db=Types()
            make=lambda code,name:OpenFrames(code,name,*tables,db=db)
        surface.weave(raw,header,frames=make(raw,header))
        frames=make(modified,path)
    code,rows,_=surface.weave(modified,path,frames=frames)
    replacement,=[r for r in rows if r["id"]==original["id"]]
    if original["contract"]!=surface.contract(replacement):raise RuntimeError("Contract drift")
    if frames:
        replacement["contract"]=surface.contract(replacement)
        surface.identity(replacement)
        if original["frame"]["fingerprint"]!=replacement["frame"]["fingerprint"]:
            raise RuntimeError("Typed contract drift")
    exe=build/"pal4_mod_p0_probe.exe"
    cmake=["cmake","-S",ROOT/"game/core/mods","-B",build]
    compile_cmd=["cmake","--build",build,"--target","pal4_mod_p0_probe","-j",str(args.jobs)]
    with tempfile.TemporaryDirectory(dir=build) as temp:
        directory=Path(temp)
        variant=directory/"recompiled.cpp"
        variant.write_bytes(code)
        override=directory/"revision.cmake"
        override.write_text("""
function(recompile_reader)
    get_target_property(files pal4_mod_p0_probe SOURCES)
    set(prior "@OLD@")
    if(NOT prior IN_LIST files)
        message(FATAL_ERROR "Expected the selected surface's package.cpp")
    endif()
    list(REMOVE_ITEM files "${prior}")
    list(APPEND files "@NEW@")
    set_property(TARGET pal4_mod_p0_probe PROPERTY SOURCES "${files}")
    set_source_files_properties("@NEW@" PROPERTIES COMPILE_OPTIONS "-O0")
endfunction()
cmake_language(DEFER CALL recompile_reader)
""".replace("@OLD@",(args.surface/path).resolve().as_posix()).replace("@NEW@",variant.as_posix()))
        try:
            subprocess.run([*cmake,"-DCMAKE_PROJECT_INCLUDE="+override.as_posix()],check=True)
            subprocess.run(compile_cmd,check=True)
            actual=run(exe,args.fixture)
            print(actual)
            if "REBUILT-BODY-71348" not in actual or "PASS native Seek" not in actual:
                raise RuntimeError("Rebuilt package reader did not receive the hook")
        finally:
            subprocess.run([*cmake,"-U","CMAKE_PROJECT_INCLUDE"],check=True)
            subprocess.run(compile_cmd,check=True)
        normal=run(exe,args.fixture)
        if "REBUILT-BODY-" in normal or "PASS native Seek" not in normal:
            raise RuntimeError("Did not restore normal optimized probe")
    if hashlib.sha256(artifact.read_bytes()).hexdigest()!=digest:raise RuntimeError("Package changed")
    print("PASS recompiled and restored",original["id"],digest)


if __name__=="__main__":
    main()
