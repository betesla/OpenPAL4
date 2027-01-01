"""Targeted semantic audit. Never write into a translation unit or build a target."""
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re

from clang_commands import ROOT, android_commands, windows_commands

# Header witnesses are real consuming translation units, not standalone
# preambles. Clang must actually report declarations in the chosen header.
WITNESS = {
    "app/sdl/feedback_snapshot.h":"app/sdl/game_feedback.cpp",
    "core/base/diagnostic_snapshots.h":"core/session/game_session.cpp",
    "core/combat/combat_model_binding.h":"core/combat/combat_model_binding.cpp",
    "core/combat/combat_model_pool_internal.h":"core/combat/combat_model_binding.cpp",
    "core/saves/settings.h":"core/saves/settings.cpp",
    "core/scene/machine_task_owner.h":"core/scene/machine_task_owner.cpp",
    "core/session/scene_music.h":"core/session/game_session.cpp",
    "render/librw/native_scene_dff.h":"render/vulkan/vulkan_scene_renderer.cpp",
    "render/librw/scene_material_lighting.h":"render/librw/character_shadow_pass.cpp",
    "render/vulkan/skin_cutout_group.h":"render/vulkan/atomic_raster.cpp",
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def scan(job):
    from clang import cindex as ci
    from clang.cindex import CursorKind as K
    platform, tu, paths, args, dest = job
    targets = {(ROOT/p).as_posix().casefold():p for p in paths}
    hashes = {p:digest((ROOT/p).read_bytes()) for p in set(paths)|{tu}}
    defs = defaultdict(list)
    other = defaultdict(list)
    kinds = (K.FUNCTION_DECL,K.CXX_METHOD,K.CONSTRUCTOR,K.DESTRUCTOR,K.CONVERSION_FUNCTION,K.FUNCTION_TEMPLATE)
    records = (K.CLASS_DECL,K.STRUCT_DECL,K.UNION_DECL,K.CLASS_TEMPLATE)
    def visit(c,stack):
        file = c.location.file
        if not file:
            return
        p = targets.get(os.path.normpath(file.name).replace("\\","/").casefold())
        if not p:
            return
        k = c.kind
        if k in (K.VAR_DECL,K.FIELD_DECL,K.CXX_CATCH_STMT,K.STRUCT_DECL) or k in kinds and not c.is_definition():
            other[p].append([c.extent.start.offset,c.extent.end.offset,k.name,c.spelling])
        children = list(c.get_children())
        if k in kinds and c.is_definition():
            body = next((v for v in children if v.kind==K.COMPOUND_STMT),None)
            if body is None:
                trial = next((v for v in children if v.kind==K.CXX_TRY_STMT),None)
                if trial:
                    body = next((v for v in trial.get_children() if v.kind==K.COMPOUND_STMT),None)
            if body is not None:
                ret = c.result_type.spelling if k not in (K.CONSTRUCTOR,K.DESTRUCTOR) else ""
                args_ = [[x.spelling,x.type.spelling,x.location.offset] for x in children if x.kind==K.PARM_DECL]
                scopes = []
                parent = c.semantic_parent
                while parent and parent.kind!=K.TRANSLATION_UNIT:
                    if parent.kind in kinds+records+(K.NAMESPACE,K.CLASS_TEMPLATE_PARTIAL_SPECIALIZATION):
                        display = parent.displayname or "(anonymous)"
                        # Never use an implementation path, line or closure
                        # number as public identity for a local method.
                        if "(lambda at " in display or "(unnamed " in display: display="(anonymous)"
                        scopes.append(display)
                    parent=parent.semantic_parent
                defs[p].append(dict(start=c.extent.start.offset,line=c.extent.start.line,
                    end=c.extent.end.offset,body=body.extent.start.offset,close=body.extent.end.offset-1,
                    name=c.spelling,kind=k.name,scopes=scopes[::-1],parameters=args_,result=ret,
                    type=c.type.spelling,local=stack))
        more=stack
        if k in kinds: more=stack+[c.displayname]
        elif k==K.LAMBDA_EXPR: more=stack+["(lambda)"]
        for v in children:
            visit(v,more)

    index = ci.Index.create()
    virtual=[]
    # An isolated branch witness, not a Switch toolchain. Limit the extra
    # conditional to the TU and its own API declarations: unrelated worker
    # headers must not attempt to import console system libraries. The token
    # width and every body byte stay unchanged.
    if "-DPAL4_PROBE" in args:
        for rel in (tu,"game/render/vulkan/atomic_submission.h"):
            path=ROOT/rel
            data=path.read_bytes()
            virtual.append((str(path),re.sub(rb"(?m)^(#[^\n]*?)\b__SWITCH__\b",rb"\1PAL4_PROBE",data)))
    unit = index.parse(str(ROOT/tu),args=args,unsaved_files=virtual)
    errors=[str(d) for d in unit.diagnostics if d.severity>=ci.Diagnostic.Error]
    if not errors:
        for cursor in unit.cursor.get_children():
            visit(cursor,[])
    out = {}
    for path in paths:
        out[path]=dict(sourceHash=hashes[path], platform=platform,tu=tu,
                       commandHash=digest(json.dumps(args).encode()),errors=errors[:8],
                       definitions=defs[path],other=other[path])
    if any(digest((ROOT/p).read_bytes())!=expected for p,expected in hashes.items()):
        raise ValueError("Translation unit changed during Clang analysis: "+tu)
    dest.write_text(json.dumps(out),encoding="utf-8")
    return (platform,tu,len(errors),errors[:1])


def schedule(paths,android,pc,cache):
    a=android_commands(android)
    w=windows_commands(pc,next(iter(a.values()))[0])
    units=defaultdict(set)
    for path in paths:
        src="game/"+WITNESS[path[5:]] if path[5:] in WITNESS else path
        for name,db in (("android",a),("windows",w)):
            if src in db:
                units[name,src].add(path)
    cache.mkdir(parents=True,exist_ok=True)
    work=[]
    for (platform,tu),targets in sorted(units.items()):
        args=(a if platform=="android" else w)[tu][1]
        dest=cache/(platform+"-"+digest(tu.encode())[:16]+".json")
        work.append((platform,tu,sorted(targets),args,dest))
        # Inactive definitions in legacy graphics branches need an independent
        # witness. These are never reported as coverage for a shipping target.
        alternate={
            "game/render/librw/native_actor_resource.cpp":["-URW_VULKAN","-DRW_GL3","-DLIBRW_HOST"],
            "game/render/librw/effect_camera_object_host.cpp":["-UPAL4_EFFECT_CAMERA_PORTABLE_ONLY"],
            "game/render/vulkan/vulkan_scene_renderer.cpp":["-DPAL4_PROBE"],
        }
        if platform=="windows" and tu in alternate:
            dest=cache/("conditional-"+digest(tu.encode())[:16]+".json")
            work.append(("conditional",tu,sorted(targets),args+alternate[tu],dest))
    return work


def collect(work,jobs):
    with ProcessPoolExecutor(max_workers=jobs) as pool:
        for n,result in enumerate(pool.map(scan,work),1):
            print(n,len(work),*result,flush=True)
