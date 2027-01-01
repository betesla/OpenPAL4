"""Offline reproduction check of all eight gameplay projects and the effect package."""
import argparse
import json
from pathlib import Path
import convert as c
from extra import baselines,effect_index,member,BIG
from extra_fetch import archive,RELEASES
from upstream import check,sha,FILES


def payload(folder,store,name,key):
    blob=(folder/name).read_bytes()
    if key.startswith("vfs/"):return blob
    check(key.startswith("stream/"),"not a file resource")
    spec=json.loads(blob)
    check(spec["schema"]==1 and spec["chunkSize"]==BIG,"descriptor")
    data=bytearray()
    for digest in spec["chunks"]:
        part=(store/digest).read_bytes()
        check(sha(part)==digest and len(part)==min(BIG,spec["size"]-len(data)),"wrong block")
        data.extend(part)
    check(len(data)==spec["size"],"truncated stream")
    return data


def verify(cache,db,stock,out):
    original=baselines(db)
    index=effect_index(stock)
    reports=json.loads((out/"sources.json").read_bytes())["entries"]
    expected={x["id"]:x for x in RELEASES if x["kind"]=="assets"}
    check(len(reports)==9 and {r["id"] for r in reports}==set(expected),"incomplete project set")
    total=ops=streams=0
    for report in reports:
        owner=report["id"]
        source=expected[owner]
        manifest,files=archive(cache,source,True)
        folder=out/report["project"]
        mod=json.loads((folder/"mod.json").read_bytes())
        resources=mod["resources"]
        check(all(mod[k]==source[k] for k in ("id","name","author","version")),"identity drift")
        check(set(resources.values())=={"content/"+p.name for p in (folder/"content").iterdir()},"extra asset")
        raw={}
        expected_keys=set()
        for path,blob in files.items():
            if path.lower().startswith("gamedata/database/"):
                k=next(n for n in FILES if path.lower().endswith("/"+n.lower()))
                raw[k]=blob
                continue
            group,dest=member(path,stock,index)
            check(sha(blob)!=sha((stock/group/dest).read_bytes()),"unaltered original member")
            key=("vfs/" if "vfs/"+dest in resources else "stream/")+dest
            check(key not in expected_keys,"collision")
            expected_keys.add(key)
            restored=payload(folder,out/"store",resources[key],key)
            check(restored==blob,path+" bytes differ")
            total+=1
            streams+=key.startswith("stream/")
        docs=[]
        for key,path in sorted(resources.items()):
            if key in expected_keys:continue
            check(key.startswith("rules/database/"+owner+"/"),"undeclared overlay")
            docs.append(json.loads((folder/path).read_bytes()))
        if not raw:
            check(not docs and owner=="dbqw.ymlx_skill" and len(report["requiresAnyOf"])==16,"effect dependency")
            continue
        audit=dict(truncated=[],overrides=[],rekeyed=[],identicalDuplicates=0,paddingBytes={},editorMetadata=[],tables={})
        edits,wanted=c.compare(original,raw,audit)
        check(all(report[k]==v for k,v in audit.items()),"audit drift")
        check([e for d in docs for e in d["edits"]]==edits,"source drift")
        for edit in edits:
            if "clone" in edit:check(edit["id"]>0,"invalid insertion")
            if edit["table"]=="Monster":check(edit.get("set",{}).get("CA_MAX_HP",1)>0,"invalid HP")
        c.replay(docs,wanted)
        ops+=len(edits)
    print(len(reports),"projects",ops,"changes",total,"byte-identical assets",streams,"streamed")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("cache","db","stock","out"):parser.add_argument("--"+key,type=Path,required=True)
    verify(**vars(parser.parse_args()))
