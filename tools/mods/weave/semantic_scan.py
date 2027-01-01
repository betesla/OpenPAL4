"""Semantic Clang witnesses for the explicit native surface source graph."""
import argparse
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import time
from concurrent.futures import ProcessPoolExecutor, wait, FIRST_COMPLETED
from clang_commands import ROOT, android_commands, windows_commands, argv, remap
from semantic_build import CONSUMERS


def launcher_command(build, path):
    # Android game command reader intentionally filters non-game targets.
    for row in json.loads((build / "compile_commands.json").read_bytes()):
        source = (Path(row["directory"]) / row["file"]).resolve()
        if source != ROOT / path:
            continue
        raw = row.get("arguments") or argv(row["command"])
        compiler = Path(raw[0])
        args = []
        tokens = iter(raw[1:])
        for token in tokens:
            if token in ("-o", "-MF", "-MT", "-MQ"):
                next(tokens)
            elif token not in ("-c", "-MD", "-MMD", "-g", "-Werror") and Path(token) != Path(row["file"]):
                args.append(token)
        resource, = (compiler.parent.parent / "lib" / "clang").glob("*/include/stddef.h")
        args += ["-resource-dir=" + resource.parents[1].as_posix(), "-Wno-error",
                 "-working-directory=" + row["directory"]]
        return compiler, args
    raise ValueError("missing Android launcher compile command: " + path)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write(path,value):
    tmp=path.with_suffix(".tmp")
    tmp.write_text(json.dumps(value,separators=(",",":")),encoding="utf8")
    tmp.replace(path)


def invalidated(paths, prior):
    """Over-approximate selected include edges, including files omitted by worker dedup.

    Lookup by basename on purpose: several compiler include directories can
    supply the same spelling. Macro includes require a fresh analysis.
    """
    previous=json.loads(prior.read_bytes())["files"]
    lookup=collections.defaultdict(set)
    reverse=collections.defaultdict(set)
    changed=set()
    for path in set(paths)|set(previous):
        lookup[path.rsplit("/",1)[-1].lower()].add(path)
    for path in paths:
        source=(ROOT/path).read_bytes()
        if path not in previous:
            if path not in CONSUMERS:changed.add(path)
        elif digest(source)!=previous[path]["sourceHash"]:
            changed.add(path)
        for token in re.findall(rb'(?m)^\s*#\s*include\s*[<"]([^"\r\n>]+)[">]',source):
            name=token.decode("utf8","ignore").replace("\\","/").rsplit("/",1)[-1].lower()
            for header in lookup.get(name,()):
                reverse[header].add(path)
    changed.update(set(previous)-set(paths))
    pending=list(changed)
    while pending:
        for path in reverse[pending.pop()]:
            if path not in changed:
                changed.add(path)
                pending.append(path)
    return changed


def setup(paths):
    global targets, seen
    targets={os.path.normcase(str(ROOT/p)):p for p in paths}
    seen=set()


def describe(t):
    from clang.cindex import TypeKind as K
    c=t.get_canonical()
    kind=c.kind
    answer=dict(spelling=t.spelling,canonical=c.spelling,kind=kind.name,size=None,
                const=c.is_const_qualified(),volatile=c.is_volatile_qualified())
    if kind in (K.LVALUEREFERENCE,K.RVALUEREFERENCE,K.POINTER):
        point=c.get_pointee()
        answer.update(pointee=point.spelling,pointeeKind=point.kind.name,pointeeConst=point.is_const_qualified())
    if kind==K.ENUM:
        e=c.get_declaration()
        if e.is_definition():
            answer["underlying"]=e.enum_type.get_canonical().kind.name
            answer["size"]=e.enum_type.get_size()
    elif 3<=kind.value<=23 or kind==K.POINTER:
        answer["size"]=c.get_size()
    return answer


def extract(job):
    import clang.cindex as ci
    from clang.cindex import CursorKind as K
    platform,tu,args,dest=job
    start=time.monotonic()
    source_hash=digest((ROOT/tu).read_bytes())
    out=dict(platform=platform,tu=tu,tuHash=source_hash,commandHash=digest(json.dumps(args).encode()),files={},errors=[])
    try:
        unit=ci.Index.create().parse(str(ROOT/tu),args=args)
        out["errors"]=[str(d) for d in unit.diagnostics if d.severity>=ci.Diagnostic.Error][:8]
        if not out["errors"]:
            functions={k.value for k in (K.FUNCTION_DECL,K.CXX_METHOD,K.CONSTRUCTOR,K.DESTRUCTOR,
                                        K.CONVERSION_FUNCTION,K.FUNCTION_TEMPLATE)}
            data={}
            accepted={}
            def visit(c,local=False):
                k=c._kind_id
                if not local and k>=40 and k not in (K.LINKAGE_SPEC.value,K.FRIEND_DECL.value):
                    return
                f=c.location.file
                if not f:
                    return
                name=f.name
                if name not in accepted:
                    path=targets.get(os.path.normcase(os.path.normpath(name)))
                    accepted[name]=path if (platform,path) not in seen else None
                path=accepted[name]
                if not path:
                    return
                if path not in data:
                    data[path]=(ROOT/path).read_bytes()
                    out["files"][path]=dict(sourceHash=digest(data[path]),definitions=[],aliases=[])
                rows=out["files"][path]
                if k in (K.TYPE_ALIAS_DECL.value,K.TYPEDEF_DECL.value):
                    rows["aliases"].append(dict(name=c.spelling,line=c.location.line,**describe(c.underlying_typedef_type)))
                    return
                if k in functions:
                    if not c.is_definition():
                        return
                    kids=list(c.get_children())
                    body=next((n for n in kids if n._kind_id==K.COMPOUND_STMT.value),None)
                    trial=next((n for n in kids if n._kind_id==K.CXX_TRY_STMT.value),None)
                    if body is None and trial:
                        body=next((n for n in trial.get_children() if n._kind_id==K.COMPOUND_STMT.value),None)
                    if not body:
                        return
                    off=body.extent.start.offset
                    end=body.extent.end.offset
                    src=data[path]
                    static=c.kind==K.CXX_METHOD and c.is_static_method()
                    rows["definitions"].append(dict(start=c.extent.start.offset,line=c.extent.start.line,
                        body=off,close=end-1,name=c.spelling,kind=c.kind.name,local=local,
                        literal=src[off:off+1]==b"{" and src[end-1:end]==b"}",functionTry=bool(trial),
                        owner=c.semantic_parent.spelling if c.semantic_parent else "",
                        static=static,constMethod=c.kind==K.CXX_METHOD and c.is_const_method(),
                        result=describe(c.result_type),
                        parameters=[dict(name=p.spelling,**describe(p.type)) for p in kids if p._kind_id==K.PARM_DECL.value]))
                    if re.search(rb"\b(?:struct|class|union)\b",src[c.extent.start.offset:end]):
                        for child in kids:
                            if child._kind_id != K.PARM_DECL.value:
                                visit(child,True)
                    return
                if k not in (K.FIELD_DECL.value,K.PARM_DECL.value,K.VAR_DECL.value) or local:
                    for child in c.get_children():
                        visit(child,local)
            for child in unit.cursor.get_children():
                visit(child)
            if source_hash!=digest((ROOT/tu).read_bytes()):
                raise ValueError("TU changed during extraction")
            seen.update((platform,p) for p in data if p!=tu)
    except Exception as error:
        out["errors"]=[repr(error)]
    if out["errors"]:
        out["files"]={}
    write(dest,out)
    return platform,tu,len(out["files"]),round(time.monotonic()-start,2),out["errors"][:1]


def arguments():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("selection","catalog","pc","android","out"):
        parser.add_argument("--"+key,required=True,type=Path)
    parser.add_argument("--jobs",type=int,default=4,choices=range(1,8))
    parser.add_argument("--limit",type=Path,help="Optional live concurrency cap (0 pauses new submissions)")
    parser.add_argument("--resume",action="store_true")
    parser.add_argument("--only",type=Path,help="JSON list of selected TU paths for focused refresh")
    parser.add_argument("--consumers",action="store_true",help="also scan auxiliary real header consumers")
    parser.add_argument("--reuse",type=Path,help="seed a new parts directory from a prior semantic.json and sibling .parts")
    return parser.parse_args()


def main():
    opts=arguments()
    directory=opts.out.with_suffix(".parts")
    directory.mkdir(parents=True,exist_ok=True)
    files={"game/"+p:plats for p,plats in json.loads(opts.selection.read_bytes()).items()}
    for path in files:
        if not (ROOT/path).resolve().is_relative_to(ROOT/"game") or not (ROOT/path).is_file():
            raise ValueError(path)
    priority=collections.Counter(r["source"] for r in json.loads(opts.catalog.read_bytes())["functions"]
                                 if not r["replace"] and not r.get("frame",{}).get("replace"))
    android=android_commands(opts.android.resolve())
    commands={"android":android,"windows":windows_commands(opts.pc.resolve(),next(iter(android.values()))[0])}
    tasks=[]
    only=set(json.loads(opts.only.read_bytes())) if opts.only else None
    paths=files.copy()
    if opts.consumers:
        for path,platforms in CONSUMERS.items():
            paths.setdefault(path,platforms)
            if path.startswith("launcher/"):
                android[path]=launcher_command(opts.android,path)
    if opts.reuse:
        if opts.only:raise ValueError("cannot seed a partial graph with --only")
        old_directory=opts.reuse.with_suffix(".parts")
        if old_directory.resolve()==directory.resolve() or not old_directory.is_dir():
            raise ValueError("--reuse requires another existing .parts directory")
        dirty=invalidated(paths,opts.reuse)
    current_hashes={}
    def current_hash(path):
        if path not in current_hashes:current_hashes[path]=digest((ROOT/path).read_bytes())
        return current_hashes[path]
    reused=0
    for path in sorted(paths,key=lambda p:(-priority[p],p)):
        if only is not None and path not in only:
            continue
        if not path.endswith((".cpp",".cc")):
            continue
        for platform in paths[path]:
            if path not in commands[platform]:
                print("no TU",platform,path,flush=True)
                continue
            args=commands[platform][path][1]
            if path not in files:
                # Unwoven host TUs can still include the woven tree first.
                # Map only the SDK mirror back to source; keep generated build inputs.
                mirror=opts.catalog.resolve().parent
                if (mirror/"game").is_dir():
                    args=[remap(arg,mirror) for arg in args]
            dest=directory/(platform+"-"+digest(path.encode())[:20]+".json")
            cached=None
            if opts.resume and dest.exists() and (not opts.reuse or path not in dirty):
                cached=dest
            elif opts.reuse and path not in dirty:
                cached=old_directory/dest.name
            if cached and cached.is_file():
                prior=json.loads(cached.read_bytes())
                previous_hash=prior.get("tuHash",prior["files"].get(path,{}).get("sourceHash"))
                if (not prior["errors"] and prior["platform"]==platform and prior["tu"]==path and
                    previous_hash==current_hash(path) and
                    prior["commandHash"]==digest(json.dumps(args).encode()) and
                    all(p in files and current_hash(p)==data["sourceHash"] for p,data in prior["files"].items())):
                    if cached!=dest:
                        write(dest,prior)
                        reused+=1
                    continue
            tasks.append((platform,path,args,dest))
    start=time.monotonic()
    print("tasks",len(tasks),"reused",reused,flush=True)
    with ProcessPoolExecutor(opts.jobs,initializer=setup,initargs=(list(files),)) as pool:
        futures=set()
        n=submitted=0
        while n<len(tasks):
            cap=opts.jobs
            if opts.limit and opts.limit.exists():
                text=opts.limit.read_text(encoding="ascii").strip()
                if text.isdecimal(): cap=min(cap,int(text))
            while len(futures)<cap and submitted<len(tasks):
                futures.add(pool.submit(extract,tasks[submitted]))
                submitted+=1
            if not futures:
                time.sleep(1)
                continue
            ready,futures=wait(futures,return_when=FIRST_COMPLETED)
            for f in ready:
                n+=1
                print(n,len(tasks),round(time.monotonic()-start,1),*f.result(),flush=True)


if __name__=="__main__":
    main()
