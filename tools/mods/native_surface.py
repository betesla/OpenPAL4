"""Generate a private engine surface from the actual Ninja player input graph.
Never edit source files or load native code from a .p4mod.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

from weave.weave import weave
from weave.frames import Frames, identity

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "game"
PREFIX = "@engine/native::"


def update(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_bytes() != content:
        tmp = path.with_name(path.name + ".tmp")
        tmp.write_bytes(content)
        # Windows can temporarily deny rename while a compiler still reads
        # the previous generation. Never fall back to truncating live files.
        for attempt in range(41):
            try:
                tmp.replace(path)
                break
            except PermissionError:
                if attempt==40:raise
                time.sleep(.25)


def inputs(ninja, build, target, out):
    files = set()
    def paths(*args):
        data = subprocess.check_output([ninja, "-C", build, "-t", *args])
        for line in set(data.decode("utf-8", "replace").splitlines()):
            path = line.strip().strip('"')
            if not path.endswith((".cpp", ".cc", ".h", ".hpp", ".inl")):
                continue
            if "/game/" not in path.replace("\\", "/"):
                continue
            # MSVC Ninja deps are often build-relative (../.../game/*.h),
            # while NDK emits absolute paths. Normalize both before comparing.
            path=Path(os.path.abspath(build/path))
            for base in (GAME, out / "game"):
                try:
                    name = path.relative_to(base).as_posix()
                except ValueError:
                    continue
                if (name.split("/")[0] in ("app","core","media","render","ports","ui","tests")
                    and (not name.startswith(("app/mods/","core/mods/","tests/")) or name.endswith((".h",".hpp",".inl")))
                    and ".." not in Path(name).parts and (GAME/name).is_file()):
                    files.add(name)
    paths("inputs", target)
    # Header deps come from the compiler, never a repository-wide glob.
    paths("deps")
    return files


def lanes(entry):
    channels = ["enter","exit"]
    for p in entry["parameters"]:
        if p["transform"]:
            channels.append("arg"+str(p["index"]))
    if entry["replace"]:
        channels.append("replace")
    if entry["resultTransform"]:
        channels.append("result")
    return channels


def contract(row):
    return dict(parameters=[p.get("abi",p["type"]) for p in row["parameters"]], result=row["return"],
                channels=lanes(row), abi=1)


def compatible_contract(before, after):
    """Replace is an independently selectable lane; old hooks retain all their lanes.

    Never accept reordered/missing old channels, parameter or result drift, or a
    version change here. Platform coverage and frame layout are checked separately.
    """
    if before == after:
        return True
    if "replace" in before["channels"] or after["channels"].count("replace") != 1:
        return False
    channels = [ch for ch in after["channels"] if ch != "replace"]
    return before == {**after, "channels": channels}


def positional(api):
    """The bridge addresses parameters by position, never by C++ name."""
    return {**api, "parameters":[{k:v for k,v in p.items() if k!="name"} for p in api["parameters"]]}


def value_types(previous):
    # The bridge writes whole objects by looking up each reflected field in
    # caller JSON. A borrowed object is a handle, not a whole-object write.
    # Container elements are values even when the container itself is a ref.
    types=previous.get("types",{})
    by_suffix={}
    for owner in types:
        parts=owner.split("::")
        for i in range(len(parts)):
            by_suffix.setdefault("::".join(parts[i:]),set()).add(owner)
    values=set()
    def mark(spelling,scope):
        spelling=re.sub(r"\s*::\s*","::",spelling)
        if "<" not in spelling and ("&" in spelling or "*" in spelling):
            return
        for token in re.findall(r"(?:::)?[A-Za-z_]\w*(?:::\w+)*",spelling):
            absolute=token.startswith("::")
            token=token.lstrip(":")
            if token not in by_suffix:
                continue
            namespace=[] if absolute else scope.split("::")
            for i in range(len(namespace),-1,-1):
                candidate="::".join(namespace[:i]+[token])
                if candidate in types:
                    values.add(candidate)
                    break
            else:
                # A using-directive may not appear in the surface. Do not
                # silently pick a single type from multiple possible matches.
                if not absolute:
                    values.update(by_suffix[token])
    def visit(api,scope):
        mark(api["result"],scope)
        for p in api["parameters"]:
            mark(p["type"],scope)
    for row in previous["functions"]:
        if frame:=row.get("frame"):
            scope=frame["owner"] or row["signature"].partition("(")[0].rpartition("::")[0]
            visit(frame,scope)
    for owner,meta in types.items():
        for method in meta["methods"]:
            visit(method,owner)
        for field in meta["fields"]:
            mark(field["type"],owner)
    return values


def reflection_breaks(previous,types):
    """Check the published visitor surface without changing generated metadata."""
    values=value_types(previous)
    errors=[]
    for owner,old in previous.get("types",{}).items():
        new=types.get(owner)
        def reject(member,was,now):
            errors.append(dict(id="type:"+owner,signature=owner+" "+member,
                               was=was,now=now,lostPlatforms=[]))
        if new is None:
            reject("type","present","absent")
            continue
        if old["factory"] and not new["factory"]:
            reject("factory",True,False)
        for group in ("fields","methods"):
            def members(meta):
                return {item["name"]:positional(item) if group=="methods" else item
                        for item in meta[group]}
            before,after=members(old),members(new)
            for name,member in before.items():
                if after.get(name)!=member:
                    reject(group+"."+name,member,after.get(name,"absent"))
            if group=="fields" and owner in values:
                for name in sorted(after.keys()-before.keys()):
                    reject("by-value fields."+name,"absent",after[name])
    return errors


def publish(out, files, ids, history, typed=False, semantic=None, open_abi=False, semantic_db=None):
    catalog, skipped, seen = [], [], {}
    source_hashes, mirrors = {}, {}
    previous=json.loads(history.read_bytes()) if history else None
    aliases={row["autoId"]:row["id"] for row in previous["functions"]
             if row["autoId"]!=row["id"]} if previous else {}
    aliases.update(ids)
    # C++ permits [[noreturn]] on the declaration alone. Conservatively
    # suppress body replacement on all overloads with the same leaf name.
    noreturn=set()
    for path in files:
        text=(GAME/path).read_text(encoding="utf-8",errors="ignore")
        noreturn.update(re.findall(r"\[\[\s*noreturn\s*\]\][^;{]*?\b(\w+)\s*\(",text))
    types,methods,records={},{},set()
    if open_abi:
        from weave.open_frames import OpenFrames, Types
        from weave.semantic_frames import SemanticFrames, Witnesses, loan_upgrade
        if semantic_db:witnesses=Witnesses(semantic_db)
        db=Types()
        db.frozen={k for k in value_types(previous) if not previous["types"][k]["factory"]} if previous else set()
    for path, platforms in sorted(files.items(),key=lambda pair:(pair[0].endswith((".cpp",".cc")),pair[0])):
        original = (GAME/path).read_bytes()
        source_hashes[path] = hashlib.sha256(original).hexdigest()
        if path.startswith(("app/mods/","core/mods/","tests/","app/sdl/test_")):
            mirrors[path]=original
            continue
        try:
            frames=Frames(original,"game/"+path,types,methods,records) if typed else None
            if semantic_db:
                frames=SemanticFrames(original,"game/"+path,types,methods,records,db=db,
                                      witnesses=witnesses,platforms=platforms)
            elif open_abi:frames=OpenFrames(original,"game/"+path,types,methods,records,db=db)
            code, rows, omitted = weave(original, "game/"+path, aliases, noreturn,
                semantic=(semantic or {}).get("game/"+path),frames=frames)
        except Exception as exc:
            raise ValueError(f"{path}: {exc}") from exc
        skipped.extend(dict(source="game/"+path, **row) for row in omitted)
        for row in rows:
            ident = row["id"]
            row["platforms"] = sorted(platforms)
            row["contract"] = contract(row)
            if ident in seen:
                other = seen[ident]
                if other["signature"] == row["signature"] and other["source"] == row["source"] and other["autoId"]==row["autoId"]:
                    if "::local" in row["signature"]:
                        raise ValueError(f"Ambiguous local class: {row['source']} {row['signature']}")
                    # Duplicate platform branches of the same symbol.
                    for old,new in zip(other["parameters"],row["parameters"],strict=True):
                        old["transform"] &= new["transform"]
                    other["replace"] &= row["replace"]
                    other["resultTransform"] &= row["resultTransform"]
                    other["contract"]=contract(other)
                    if other.get("frame")!=row.get("frame"):other.pop("frame",None)
                    other.setdefault("variants",[]).append(row["line"])
                    continue
                raise ValueError(f"Ambiguous native ID: {other} vs {row}")
            seen[ident] = row
            catalog.append(row)
        if any("valueCodec" in r.get("frame",{}) for r in rows):
            marker=b'#include "core/mods/frame.h"\n'
            if not marker in code:raise ValueError("missing frame include: "+path)
            code=code.replace(marker,marker+b'#include "core/mods/frame_values.h"\n',1)
        mirrors[path]=code
    if set(ids)-{r["autoId"] for r in catalog}:
        raise ValueError("Identity migration points to an unknown function")
    catalog.sort(key=lambda r:r["id"])
    frames={r["id"]:identity(r) for r in catalog if "frame" in r}
    # Reconstruct old observer tokens even on clean builds without a history
    # file. Never trust an arbitrary baseline digest as a new permission.
    observers={}
    for row in catalog:
        f=row.get("frame",{})
        if f.get("returnPolicy")!="original-only":continue
        old={k:v for k,v in f.items() if k!="returnPolicy"}
        old["phases"]=["before","after"]
        identity(dict(row,frame=old))
        observers[row["id"]]=old
        f["compatibleFingerprints"]=[old["fingerprint"]]
    if history:
        errors=[]
        for row in previous["functions"]:
            new=seen.get(row["id"])
            lost=sorted(set(row.get("platforms",()))-set(new.get("platforms",()) if new else ()))
            old_frame=row.get("frame")
            new_frame=(new or {}).get("frame")
            if semantic_db and new_frame and old_frame and row["id"] not in observers and old_frame.get("compatibleFingerprints"):
                new_frame["compatibleFingerprints"]=old_frame["compatibleFingerprints"]
            drift=old_frame is not None and (new_frame is None or positional(old_frame)!=positional(new_frame))
            if drift and row["id"] in observers and positional(old_frame)==positional(observers[row["id"]]):
                drift=False
            if (drift and semantic_db and new and new.get("evidence")=="clang-address" and
                    loan_upgrade(positional(old_frame),positional(new_frame))):
                new_frame["compatibleFingerprints"]=[old_frame["fingerprint"]]
                drift=False
            if new is None or not compatible_contract(row["contract"],new["contract"]) or lost or drift:
                errors.append({"id":row["id"],"signature":row["signature"],
                    "was":row["contract"],"now":new["contract"] if new else "absent","lostPlatforms":lost})
                if drift:
                    errors[-1].update(wasFrame=old_frame,nowFrame=new_frame)
        errors.extend(reflection_breaks(previous,types))
        update(out/"breaking.json",json.dumps(errors,indent=2).encode())
        if errors:
            raise ValueError(f"{len(errors)} ABI breaks; see breaking.json")
    compiled=[]
    for row in catalog:
        if row.get("retired"):
            row["sites"]={}
            continue
        entry=json.dumps(row["contract"],sort_keys=True,separators=(",",":"))
        token=hashlib.sha256(entry.encode()).hexdigest()
        flags=sum(1<<p["index"] for p in row["parameters"] if p["transform"])
        if flags.bit_length()>64: raise ValueError("Parameter index exceeds 63")
        mode=0
        if "frame" in row:
            f=row["frame"]
            if f.get("returnPolicy")=="original-only":mode=5
            elif f.get("returnPolicy")=="presence-or-empty":mode=6
            else:mode=1 if f["replace"] else 4 if "borrowFrom" in f else 2 if f["phases"]==["before"] else 3
        compat=row.get("frame",{}).get("compatibleFingerprints",[])
        if any(not re.fullmatch("[0-9a-f]{64}",fp) for fp in compat):raise ValueError("bad legacy fingerprint")
        suffix=',"'+','.join(compat)+'"' if compat else ""
        record='    {0x%sULL,0x%xULL,%s,%s,"%s",%d,"%s"%s},\n' % (
            row["id"],flags,str(row["replace"]).lower(),str(row["resultTransform"]).lower(),token,
            mode,frames.get(row["id"],""),suffix)
        if row["platforms"]==["windows"]:
            record="#ifndef __ANDROID__\n"+record+"#endif\n"
        elif row["platforms"]==["android"]:
            record="#ifdef __ANDROID__\n"+record+"#endif\n"
        compiled.append(record)
        row["sites"]={}
        for channel in lanes(row):
            key=PREFIX+row["id"]+"."+channel+"(i32)->i32"
            row["sites"][channel]={"target":key,"fingerprint":hashlib.sha256(
                ("pal4.native.v1:"+key+":"+token).encode()).hexdigest()}
    # Do not mutate build inputs on a failed migration.
    for path,code in mirrors.items():
        update(out/"game"/path, code)
    update(out/"native_sites.inc","".join(compiled).encode())
    extra={"openAbi":2,"aliases":{k:next(iter(v)) for k,v in db.aliases.items() if len(v)==1},
           "enums":sorted(db.enums)} if open_abi else {}
    update(out/"functions.json",json.dumps({"format":1,"functions":catalog,"skipped":skipped,"types":types,**extra},
        separators=(",",":")).encode())
    update(out/"inputs.json",json.dumps(source_hashes,indent=2).encode())
    outputs={"game/"+k:hashlib.sha256(v).hexdigest() for k,v in mirrors.items()}
    for name in ("native_sites.inc","functions.json","inputs.json"):
        outputs[name]=hashlib.sha256((out/name).read_bytes()).hexdigest()
    update(out/"outputs.json",json.dumps(outputs,sort_keys=True).encode())
    update(out/"sources.txt","".join(p+"\n" for p in sorted(files) if p.endswith((".cpp",".cc"))).encode())
    print(json.dumps(dict(files=len(files),functions=len(catalog),skipped=len(skipped),
                    parameters=sum(any(p["transform"] for p in r["parameters"]) for r in catalog),
                    replaceable=sum(r["replace"] for r in catalog))))


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--pc",type=Path)
    cli.add_argument("--android",type=Path)
    cli.add_argument("--ninja",default="ninja")
    cli.add_argument("--out",type=Path,required=True)
    cli.add_argument("--ids",type=Path)
    cli.add_argument("--baseline",type=Path)
    cli.add_argument("--typed",action="store_true",help="Generate V2 frame wrappers and reflected class metadata")
    cli.add_argument("--open-abi",action="store_true",help="P2: add value codecs, checked loans and expanded lifecycle frames")
    cli.add_argument("--clang-report",type=Path)
    cli.add_argument("--semantic-db",type=Path,help="P3: require both target Clang witnesses for new adapters")
    cli.add_argument("--list",type=Path)
    cli.add_argument("--selection",type=Path)
    args=cli.parse_args()
    if args.semantic_db and not args.open_abi:cli.error("--semantic-db requires --open-abi")
    out=args.out.resolve()
    if out.is_relative_to(ROOT):
        raise ValueError("Use an isolated output outside the checkout")
    files={}
    if args.selection:
        for name, platforms in json.loads(args.selection.read_bytes()).items():
            path=(GAME/name).resolve(strict=True)
            if not path.is_relative_to(GAME) or not path.is_file() or path.relative_to(GAME).as_posix()!=name:
                raise ValueError(name)
            files[name]=set(platforms)
    for platform,build,target in (("windows",args.pc,"pal4-windows-vulkan"),("android",args.android,"pal4_android")):
        if build:
            for name in inputs(args.ninja,build,target,out):
                files.setdefault(name,set()).add(platform)
    if args.list:
        for name in args.list.read_text().splitlines():
            path=(GAME/name).resolve(strict=True)
            if not path.is_relative_to(GAME) or not path.is_file():
                raise ValueError(name)
            files.setdefault(path.relative_to(GAME).as_posix(),set()).add("probe")
    # The desktop and mobile player enable different route drivers. A relative
    # include from an original driver would re-enter uninstrumented headers.
    if "app/sdl/main.cpp" in files:
        player=(GAME/"app/sdl/main.cpp").read_text(encoding="utf-8")
        for driver in re.findall(r'^\s*#include\s+"([\w.-]+\.h)"',player,re.M):
            route="tests/routes/"+driver
            if (GAME/route).is_file():
                files.setdefault(route,set()).update(files["app/sdl/main.cpp"])
    if not files: cli.error("No engine sources")
    ids=json.loads(args.ids.read_bytes()) if args.ids else {}
    if not isinstance(ids,dict) or any(not re.fullmatch(r"[a-f0-9]{16}",x) for pair in ids.items() for x in pair):
        raise ValueError("Expected new auto id -> stable id")
    semantic=json.loads(args.clang_report.read_bytes())["files"] if args.clang_report else None
    publish(out,files,ids,args.baseline or ((out/"functions.json") if (out/"functions.json").exists() else None),args.typed or args.open_abi,semantic,args.open_abi,args.semantic_db)
    update(out/"selection.json",json.dumps({k:sorted(v) for k,v in files.items()},sort_keys=True).encode())


if __name__=="__main__":
    main()
