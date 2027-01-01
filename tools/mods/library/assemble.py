"""Sign redistributable VK projects with an independent key; keep author credits separate."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from imported import extra_editions, outfits

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
BASE="pal4.base"

def check(ok,msg):
    if not ok:raise ValueError(msg)

def read(p):
    return json.loads(p.read_bytes())

def save(p,v):
    p.write_text(json.dumps(v,ensure_ascii=False,indent=2)+"\n",encoding="utf8")

def sha(p):
    with p.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def run(*args):
    proc=subprocess.run(list(map(str,args)),capture_output=True,timeout=180)
    if proc.returncode:
        raise ValueError((proc.stdout+proc.stderr)[:1800].decode("utf8","replace"))
    doc=json.loads(proc.stdout)
    check(doc["ok"],doc)
    return doc["data"]

def catalog(suites=None, extra=None, documents=None, additional=None, costumes=None, textures=None, timeline=None, adaptive=None, companion=None, installed=None, actorfx=None, viewport=None, flight=None, dream=None, feast=None, sound_bank=None, sound_metadata=None):
    replacements={}
    for batch in additional or ():
        editions=extra_editions(batch)
        check(not replacements.keys() & editions.keys(),"duplicate converted suite")
        replacements.update(editions)
    upstream=read(HERE/"sources.json")["entries"]
    for row in read(HERE/"gameplays/extra_sources.json")["entries"]:
        if row["kind"]=="native":
            check(row["id"] not in upstream,"ambiguous native release")
            upstream[row["id"]]=dict(row,sourceKey=row["public_key"],feed=row["update_url"],
                                     description=row["name"])
    if sound_bank:
        from converters.sound_bank import edition as bank_edition
        if sound_metadata:
            from converters.voice_source import SOUND, listing, release
            upstream[SOUND] = release(sound_metadata, SOUND, listing(sound_metadata, SOUND))
        with tempfile.TemporaryDirectory() as temp:
            yield bank_edition(sound_bank, Path(temp), upstream)
    for project in sorted(HERE.glob("*/mod.json")):
        name=project.parent.name
        row=upstream[name]
        check(not row.get("unverified"),"unverified release: "+name)
        yield name,project.parent,row
    yield from outfits(costumes,upstream)
    if feast:
        from feast_port.editions import editions as feast_editions
        yield from feast_editions(feast,upstream)
    if dream:
        from dream_port.editions import editions as dream_editions
        yield from dream_editions(dream,upstream)
    if flight:
        from flight.verify import edition as flight_edition
        yield flight_edition(flight,upstream)
    if viewport:
        from converters.viewport import projects as viewport_projects
        yield from viewport_projects(viewport,upstream)
    if actorfx:
        from actorfx.editions import editions as actor_editions
        check(read(actorfx/"receipt.json").get("requireRuntime") is True,
              "actor effects must declare runtime requirements; regenerate with --require-runtime")
        yield from actor_editions(actorfx,upstream)
    if installed:
        from converters.installed import editions
        with tempfile.TemporaryDirectory() as temp:
            yield from editions(installed,Path(temp),upstream)
    if adaptive:
        name="aither.adaptive_hd"
        project=adaptive/name
        entry=upstream[name]
        check(entry["sha256"]=="746c98bdf54918bae70ed7fd815ed4efaf6c1ec4ad0bc0f7483adef0be732a71",
              "adaptive HD source changed; verify before repacking")
        tree=hashlib.sha256()
        for member in sorted(project.rglob("*"),key=lambda f:f.relative_to(project).as_posix()):
            check(not member.is_symlink() and member.resolve().is_relative_to(project.resolve()),"external atlas file")
            if member.is_file():
                tree.update(member.relative_to(project).as_posix().encode()+b"\0"+bytes.fromhex(sha(member)))
        check(tree.hexdigest() in {"5a851bc61f2ddf0394260cf714f30376451ee1f87011484eee99c6285a815627",
                                     "327ab68f39fce628bba0dc54e2f3ba7aca06be28483fe09bcdb804743a6d2496"},
              "adaptive HD conversion differs from the verified full project")
        yield name,project,entry
    if companion:
        from companion.verify import edition
        yield edition(companion,upstream)
    if timeline:
        from timeline.verify_source import edition
        yield edition(timeline,upstream)
    if textures:
        from actor_textures.convert import projects
        yield from projects(textures,upstream)
    yield from replacements.values()
    for folder, kind in ((extra, "assets"), (documents, "docs")):
        if not folder:continue
        known={r["id"]:r for r in read(HERE/"gameplays/extra_sources.json")["entries"] if r["kind"]==kind}
        current=read(folder/"sources.json")["entries"]
        check(sorted(known)==sorted(r["id"] for r in current),"incomplete "+kind+" migration")
        for r in current:
            name=r["id"]
            row=known[name]
            check(all(row[k]==r[k] for k in row),"different source: "+name)
            yield name,folder/"projects"/name,dict(row,description=r["description"],sourceKey=row["public_key"],
                                                   feed=row["update_url"])
    if not suites:return
    pinned=read(HERE/"gameplays/sources.json")
    known={r["id"]:r for r in pinned["entries"]}
    current=read(suites/"sources.json")
    check(current["publicKey"]==pinned["publicKey"],"wrong source key")
    for r in current["entries"]:
        name=r["id"]
        row=known[name]
        check(all(row[k]==r[k] for k in row),"different source: "+name)
        if name in replacements:
            continue
        yield name,suites/"projects"/name,dict(row,description=r["description"],sourceKey=pinned["publicKey"],
                                               feed=row["update_url"])
    check(sorted(known)==sorted(r["id"] for r in current["entries"]),"missing projects")

def stage_block(source,dest,name,size=None):
    check(re.fullmatch("[0-9a-f]{64}", name),"invalid stream block id")
    origin=source/name
    check(not origin.is_symlink() and origin.is_file() and
          (size is None or origin.stat().st_size==size) and sha(origin)==name,"missing or corrupt block "+name)
    dest.mkdir(exist_ok=True)
    target=dest/name
    if not target.exists():shutil.copyfile(origin,target)
    check(not target.is_symlink() and sha(target)==name,"stream store collision")

def verify_edition(name, manifest, entry):
    check(manifest["id"]==name,"project identity mismatch: "+name)
    check(manifest.get("author",entry["author"])==entry["author"],"credit drift: "+name)
    if manifest["version"]==entry["version"] and not manifest.get("legacyPortVersion"):return
    # Native port versions sometimes already exceed the original release. A
    # different semver is not evidence of origin; verify the source separately.
    origin=manifest.get("origin",{})
    check(origin.get("id")==name and all(origin.get(k)==entry[k] for k in
          ("version","sha256","sourceKey","author")),"unverified source of port: "+name)
    prior=manifest.get("legacyPortVersion")
    def triple(version):
        check(isinstance(version,str) and re.fullmatch(r"(?:0|[1-9]\d*)(?:\.(?:0|[1-9]\d*)){2}",version),
              "invalid port version: "+name)
        return tuple(map(int,version.split(".")))
    if prior is not None:
        check(triple(manifest["version"])>=triple(prior),"downgrade from previous port: "+name)

def port_manifest(name, manifest, entry):
    """Keep signed upstream identity separate from an installable VK revision."""
    verify_edition(name, manifest, entry)
    revision = entry.get("portEdition")
    if not revision:
        return manifest
    result = dict(manifest, legacyPortVersion=manifest["version"], version=revision["version"])
    verify_edition(name, result, entry)
    check(result["version"] != manifest["version"], "edition reused version: "+name)
    if revision["pins"]:
        requested = manifest["requires"]["packages"]
        check(revision["pins"].keys() <= requested.keys(), "unknown edition dependency: "+name)
        result["requires"] = dict(manifest["requires"], packages={**requested, **revision["pins"]})
    return result


def add_batch_policy(folder, manifest, entry, recipe):
    """A database edition can ship its own signed combat policy alongside the tables."""
    name=manifest["id"]
    caps=manifest["requires"]["capabilities"]
    key="rules/combat-policy/"+name
    dest=folder/"content/batch-policy.json"
    check(recipe["sha256"]==entry["sha256"] and not dest.exists() and key not in manifest["resources"],
          "stale or conflicting battle edition recipe: "+name)
    check("vk.save.branch@1" in caps and any(k.startswith("rules/database/") for k in manifest["resources"]),
          "integrated policy needs a private database branch")
    check(not recipe["policy"].keys() & {"schema","parents"},"reserved field in batch rules")
    save(dest,dict(schema=1,parents={name:manifest["version"]},**recipe["policy"]))
    manifest["resources"][key]="content/batch-policy.json"
    if "vk.combat.policy@1" not in caps:caps.append("vk.combat.policy@1")

def declare_assets(manifest):
    """Attach the runtime contracts for imported resource mounts, not inferred script privileges."""
    keys = manifest.get("resources", {})
    for prefixes, capability in (
            (("stream/", "vfs/", "actors/"), "vk.resource.overlay@1"),
            (("stream/actors/palactor/", "vfs/actors/palactor/"), "vk.wardrobe.texture@1")):
        if not any(key.startswith(prefixes) for key in keys):
            continue
        if capability in manifest.get("optional", {}).get("capabilities", []):
            continue
        caps = manifest.setdefault("requires", {}).setdefault("capabilities", [])
        if capability not in caps:
            caps.append(capability)

def build(a):
    check(not a.out.is_relative_to(ROOT) and not a.key.is_relative_to(ROOT),"use private paths outside checkout")
    a.out.mkdir(parents=True,exist_ok=False)
    package=a.out/"packages"
    package.mkdir()
    rows={}
    requested=set(getattr(a,"only",None) or [])
    batch_rules=read(HERE/"gameplays/batch_rules.json")
    # An upstream "requires one of these suites" is a marker interface.
    # No engine allowlist, version check by filename, or fake guest script.
    compatible = {r["id"]:r["requiresAnyOf"]
                  for r in read(HERE/"gameplays/extra_sources.json")["entries"] if r.get("requiresAnyOf")}
    # Policy add-ons may accept any one of several projects. Expose that
    # contract to the manager before it tries to mount the policy itself.
    for path in sorted(HERE.glob("*/mod.json")):
        spec=read(path)
        for resource,member in spec.get("resources",{}).items():
            if not resource.startswith("rules/combat-policy/"):
                continue
            parents=read(path.parent/member)["parents"]
            if not set(spec.get("requires",{}).get("packages",{})).intersection(parents):
                compatible[spec["id"]]=list(parents)
    for name,source,entry in catalog(a.suites, a.extra, a.documents, a.additional, a.outfits, getattr(a,'textures',None), getattr(a,'timeline',None), getattr(a,'adaptive',None), getattr(a,'companion',None), getattr(a,'installed',None),
                                     getattr(a,'actorfx',None), getattr(a,'viewport',None),
                                     getattr(a,'flight',None), getattr(a,'dream',None), getattr(a,'feast',None), getattr(a,'sound_bank',None),
                                     getattr(a,'sound_metadata',None)):
        if requested and name not in requested:
            continue
        check(name not in rows,"duplicate package: "+name)
        manifest=port_manifest(name,read(source/"mod.json"),entry)
        declare_assets(manifest)
        for addon, providers in compatible.items():
            api=addon+".compatible"
            if name==addon:
                manifest.setdefault("requires",{}).setdefault("interfaces",{})[api]="^1.0.0"
            elif name in providers:
                manifest.setdefault("provides",{})[api]={"version":"1.0.0","multi":False}
        origin=dict(id=name,version=entry["version"],author=entry["author"],name=entry["name"],
                    url=entry["feed"],sha256=entry["sha256"],sourceKey=entry["sourceKey"])
        for k in ("publisher","publisherName","signedAuthor","homepage","feedSha256","assetSource"):
            if entry.get(k):origin[k]=entry[k]
        # Original author identity belongs in signed package metadata, not in the trust map.
        manifest.update(author=entry["author"],name=entry["name"],origin=origin)
        manifest.setdefault("description",entry["description"])
        manifest.setdefault("homepage",entry.get("homepage"))
        for key,member in manifest.get("resources",{}).items():
            if key.startswith("stream/"):
                descriptor=source/member
                check(descriptor.resolve().is_relative_to(source.resolve()),"external resource")
                for block in read(descriptor)["chunks"]:
                    store=source.parent/"store" if source.parent==getattr(a,"adaptive",None) else source.parents[1]/"store"
                    stage_block(store,a.out/"store",block)
        dest=package/(name+".p4mod")
        with tempfile.TemporaryDirectory(dir=a.out) as work:
            folder=Path(work)/"src"
            shutil.copytree(source,folder,ignore=shutil.ignore_patterns("__pycache__","*.pem"))
            if name in batch_rules:add_batch_policy(folder,manifest,entry,batch_rules[name])
            save(folder/"mod.json",manifest)
            info=run(sys.executable,"-B",a.sdk/"build.py",folder,dest,"--host",a.host,"--key",a.key)
        check(info["digest"]==sha(dest) and info["id"]==name,"build identity")
        check(not info["contracts"]["undeclared"],info["contracts"])
        rows[name]=dict(origin=origin,version=manifest["version"],key=info["publicKey"],digest=info["digest"],size=dest.stat().st_size,
                        description=manifest["description"],requires=manifest.get("requires",{}),
                        provides=manifest.get("provides",{}))
        print(name,manifest["version"],entry["author"],dest.stat().st_size,flush=True)
    check(not requested or set(rows)==requested,"missing selected projects: "+", ".join(sorted(requested-set(rows))))
    save(a.out/"index.json",dict(host=sha(a.host),entries=rows))

def profile(host,base,dist,out,enabled,settings=None):
    check(not out.resolve().is_relative_to(ROOT),"private output path required")
    index=read(dist/"index.json")
    trust={BASE:read(base/"trust.json")[BASE]}
    check(len(set(enabled))==len(enabled) and BASE not in enabled,"duplicate package")
    out.mkdir(parents=True,exist_ok=False)
    lib=out/"library"
    lib.mkdir()
    shutil.copyfile(base/"library"/(BASE+".p4mod"),lib/(BASE+".p4mod"))
    for name in enabled:
        spec=index["entries"][name]
        src=dist/"packages"/(name+".p4mod")
        check(sha(src)==spec["digest"],"package was modified")
        trust[name]=spec["key"]
        shutil.copyfile(src,lib/src.name)
    data=dict(base=BASE,enabled=enabled)
    if settings:data["settings"]=settings
    save(out/"profile.json",data)
    save(out/"trust.json",trust)
    inspected=run(host,"catalog",lib,out/"trust.json")
    for name in enabled:
        check(inspected[name]["origin"]==index["entries"][name]["origin"],"unverified credits: "+name)
    resolution=run(host,"plan",lib,out/"trust.json",out/"profile.json")
    if resolution["streams"]:save(out/"blocks.json",resolution["streams"])
    for block,size in resolution["streams"].items():
        stage_block(dist/"store",out.parent/"store",block,size)
    plan=run(host,"apply",lib,out/"trust.json",out/"profile.json",out/"profile.lock")
    check(plan["active"] and plan["lock"]==read(out/"profile.lock"),"inactive profile")
    print(out.name,plan["lockSha256"],flush=True)
    return plan

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    sub=parser.add_subparsers(required=True,dest="command")
    build_cmd=sub.add_parser("build")
    profile_cmd=sub.add_parser("profile")
    for cmd in (build_cmd,profile_cmd):
        cmd.add_argument("--out",type=lambda s:Path(s).resolve(),required=True)
        cmd.add_argument("--host",type=lambda s:Path(s).resolve(),required=True)
    build_cmd.add_argument("--only",nargs="+",help="explicit package IDs for a small private rebuild; include all their dependencies")
    build_cmd.add_argument("--suites",type=Path)
    build_cmd.add_argument("--extra",type=Path)
    build_cmd.add_argument("--documents",type=Path)
    build_cmd.add_argument("--additional",type=Path,action="append",help="large conversions, including full inherited reissues")
    build_cmd.add_argument("--outfits",type=Path,help="verified wardrobe projects and their receipt")
    build_cmd.add_argument("--adaptive",type=Path,help="verified full HD atlas conversion and store")
    build_cmd.add_argument("--feast",type=Path,help="verified private stage project; local music only")
    build_cmd.add_argument("--dream",type=Path,help="verified story and camera source projects")
    build_cmd.add_argument("--flight",type=Path,help="verified travel director project")
    build_cmd.add_argument("--actorfx",type=Path,help="verified character and cloth packs with runtime requirements")
    build_cmd.add_argument("--viewport",type=Path,help="verified wide UI conversions with a private atlas store")
    build_cmd.add_argument("--sound-bank",type=Path,help="offline sound bank ZIP with verified signed publisher feed")
    build_cmd.add_argument("--sound-metadata",type=Path,help="local pinned catalog + signed sound_balance feed; no downloads")
    build_cmd.add_argument("--installed",type=Path,help="original verified PAL4Mods packages directory (text scripts and dialogue)")
    build_cmd.add_argument("--companion",type=Path,help="signed offline guest project and block store")
    build_cmd.add_argument("--timeline",type=Path,help="verified offline timeline receipt and project")
    build_cmd.add_argument("--textures",type=Path,help="verified actor texture volumes with common store")
    build_cmd.add_argument("--key",type=lambda s:Path(s).resolve(),required=True)
    build_cmd.add_argument("--sdk",type=Path,default=HERE.parent)
    profile_cmd.add_argument("--base",type=Path,required=True)
    profile_cmd.add_argument("--dist",type=Path,required=True)
    profile_cmd.add_argument("enabled",nargs="*")
    a=parser.parse_args()
    if a.command=="build":
        check(not a.sound_metadata or a.sound_bank,"--sound-metadata requires --sound-bank")
        build(a)
    else:profile(a.host,a.base,a.dist,a.out,a.enabled)

if __name__=="__main__":
    main()
