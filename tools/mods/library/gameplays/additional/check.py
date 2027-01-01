"""Check signed VK products and source identity without launching the game."""
import json
import os
import subprocess
from pathlib import Path
import tempfile

import projects as p
from assets import check,sha,details,ef,eligible
import sfx
import convert


def cli(host,*args):
    run=subprocess.run([host,*args],capture_output=True,timeout=120)
    response=json.loads(run.stdout)
    check(run.returncode==0 and response["ok"],str(response.get("error",""))[:320])
    return response["data"]


def files(package):
    raw=package.read_bytes()[:-64]
    check(raw[:8]==b"P4MOD1\r\n","bad archive header")
    cursor=8
    def length():
        nonlocal cursor
        raw_len=raw[cursor:cursor+4]
        cursor+=4
        return int.from_bytes(raw_len,"little")
    entries={}
    for i in range(length()):
        n=length()
        m=length()
        key=raw[cursor:cursor+n].decode("ascii")
        cursor+=n
        entries[key]=raw[cursor:cursor+m]
        cursor+=m
    check(cursor==len(raw),"archive length")
    return entries


def authenticate(args,rec,library,trust):
    owner=rec["id"]
    manifest=cli(args.host,"inspect",library/(owner+".p4mod"),trust)
    check(manifest["digest"]==rec["vkDigest"],"VK digest mismatch")
    meta,source,raw,payload=p.origin(args,owner)
    check(all(meta[key]==manifest[key]==rec[key] for key in ("id","name","version","author")) and
          source["author"]==rec["signedAuthor"],"attribution mismatch")
    verified=ef.tagged_manifest(args.cache,payload,True)
    check(payload["public_key"]==rec["assetSource"]["public_key"] and
          payload["manifestSha256"]==rec["assetSource"]["manifestSha256"],"asset signer mismatch")
    archive=files(library/(owner+".p4mod"))
    project=args.out/rec["project"]
    expected=json.loads((project/"mod.json").read_bytes())
    check(json.loads(archive["mod.json"])==dict(expected,functions=[]),"unexpected manifest edits")
    check(set(archive)=={"mod.json","sdk/pal4.h","sdk/pal4.d.ts",*expected["resources"].values()},"unexpected member")
    for key,blob in archive.items():
        if key.startswith("content/"):check(blob==(project/key).read_bytes(),"wrong author project: "+key)
    edits=[e for k,v in sorted(expected["resources"].items()) if k.startswith("rules/database/")
           for e in json.loads(archive[v])["edits"]]
    check(len(edits)==rec["edits"] and sha(convert.dump(edits))==rec["sha256Edits"],"database drift")
    # Recreate typed deltas from separately authenticated DB bytes, not just
    # from the local unsigned provenance report. Replays every resulting table.
    with tempfile.TemporaryDirectory(dir=args.workspace) as tmp:
        dest=Path(tmp)
        (dest/"content").mkdir()
        model=dict(id=owner,requires=dict(capabilities=[]),resources={})
        audit=dict(meta)
        generate=p.database
        if args.bulk:
            from large import project_database
            generate=lambda mod,report,base,raw,root: project_database(base,raw,report,mod,root)
        generate(model,audit,p.extra.baselines(args.db),raw,dest)
        check(model["resources"]=={k:v for k,v in expected["resources"].items() if k.startswith("rules/database/")},
              "missing database resource")
        for path in model["resources"].values():
            check((dest/path).read_bytes()==archive[path],"wrong database delta: "+path)
        for field in ("edits","bytes","tables","monster2501","references","budget","sha256Edits"):
            check(json.loads(convert.dump(audit.get(field)))==rec.get(field),"wrong report: "+field)
    source_files={f["path"]:f for f in verified["files"]}
    active=set()
    mounts={k.split("/",1)[1]:k for k in expected["resources"] if k.startswith(("stream/","vfs/"))}
    scripts=rec.get("scripts",{})
    check(bool(scripts)==args.bulk,"missing or unexpected source modules")
    if scripts:
        check(len(scripts)==36 and {k for k in mounts if k.startswith("script-source/")}==
              {"script-source/"+stem+".as" for stem in scripts},"module inventory mismatch")
        for stem,item in scripts.items():
            path=item["source"]
            record=source_files[path]
            raw_source=ef.tagged_source(args.cache,payload,record,True)
            source=archive[expected["resources"]["vfs/script-source/"+stem+".as"]]
            check(sha(raw_source)==item["sha256"]==record["sha256"] and
                  raw_source.decode("gbk").replace("\r\n","\n").encode("utf8")==source and
                  sha(source)==item["converted"],"source conversion drift")
            check(rec["excluded"].get(path)=="separate text module","missing script attribution")
    for item in rec["assets"]:
        path=item["source"]
        record=source_files[path]
        check((eligible(record) or (sfx.approved(record) and "evidence" in item)) and
              record["sha256"]==item["sha256"] and record["size"]==item["size"],"unverified member")
        check(path not in active,"duplicated source path")
        active.add(path)
        for logical in item["keys"]:
            key=mounts[logical]
            data=archive[expected["resources"][key]]
            if key.startswith("stream/"):
                desc=json.loads(data)
                check(desc["schema"]==1 and desc["chunkSize"]==p.extra.BIG,"invalid stream descriptor")
                chunks=[]
                for h in desc["chunks"]:
                    chunk=(args.out/"store"/h).read_bytes()
                    check(sha(chunk)==h,"corrupt block")
                    chunks.append(chunk)
                data=b"".join(chunks)
                check(len(data)==desc["size"],"truncated stream")
            ef.checked(record,data)
    check(not active.intersection(rec["excluded"]) and
          active|rec["excluded"].keys()=={f for f in source_files if not f.lower().startswith("gamedata/database/")},
          "incomplete source accounting")


def main():
    parser=p.parser()
    parser.add_argument("--bulk",action="store_true",help="Check isolated suite with AS source")
    parser.add_argument("--inspect-only",action="store_true",help="Verify signatures and content without resolver")
    parser.add_argument("--base",type=Path,required=True,help="Private root containing library/pal4.base.p4mod and trust.json")
    args=parser.parse_args()
    if args.bulk:
        from source_modules import RELEASE
        args.ids=[RELEASE["id"]]
    check(args.host and not args.workspace.resolve().is_relative_to(p.HERE.parents[3]),"outside workspace required")
    items=json.loads((args.out/"sources.json").read_bytes())["entries"]
    trust=json.loads((args.out/"trust.json").read_bytes())
    check(set(trust)==set(args.ids)=={r["id"] for r in items},"missing releases")
    trust["pal4.base"]=json.loads((args.base/"trust.json").read_bytes())["pal4.base"]
    with tempfile.TemporaryDirectory(dir=args.workspace) as tmp:
        root=Path(tmp)
        lib=root/"library";lib.mkdir()
        trust_path=root/"trust.json"
        trust_path.write_bytes(convert.dump(trust))
        os.link(args.base/"library"/"pal4.base.p4mod",lib/"pal4.base.p4mod")
        for rec in items:
            name=rec["id"]+".p4mod"
            os.link(args.out/"library"/name,lib/name)
        for rec in items:
            owner=rec["id"]
            authenticate(args,rec,lib,trust_path)
            if args.inspect_only:
                print(owner,"verified signatures and payloads; resolver NOT checked",flush=True)
                continue
            profile=root/"profile.json"
            profile.write_bytes(convert.dump(dict(base="pal4.base",enabled=[owner])))
            plan=cli(args.host,"plan",lib,trust_path,profile)
            check(plan["lock"]["packages"][owner]["digest"]==rec["vkDigest"],"wrong resolved identity")
            print(owner,"verified",len(rec["assets"]),"assets,",rec["edits"],"edits",flush=True)


if __name__=="__main__":
    main()
