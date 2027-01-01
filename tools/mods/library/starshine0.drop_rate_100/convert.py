"""Reproduce and validate the VK delta against the author's signed database export."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import sys
from zipfile import ZipFile
HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE.parent),str(HERE.parents[2]/'portable')]
from game_database_reader import read_database
from upstream import verify, require, read, write

def derive(stock, package, metadata):
    require(sha256(package.read_bytes()).hexdigest()==metadata["sha256"],"release digest")
    with ZipFile(package) as z:
        raw=z.read("mod.json")
        verify(raw,z.read("mod.sig"),metadata["sourceKey"])
        m=json.loads(raw)
        require(m["version"]==metadata["version"] and m["author"]==metadata["author"] and
                m["id"]==HERE.name,"wrong release")
        desc,=m["files"]
        data=z.read(desc["path"])
        require(sha256(data).hexdigest()==desc["sha256"],"database digest")
    original=read_database(stock.read_bytes())["tables"]
    variant=read_database(data)["tables"]
    require(set(original)==set(variant) and
            [k for k in original if original[k]!=variant[k]]==["Monster"],"unexpected tables")
    a,b=original["Monster"],variant["Monster"]
    require(a["fields"]==b["fields"],"schema mismatch")
    fields=[column["name"] for column in a["fields"]]
    rates={f"MDT_{i}_RATE" for i in range(1,5)}
    edits=[]
    for row,updated in zip(a["rows"],b["rows"],strict=True):
        changes={key:y for key,x,y in zip(fields,row,updated,strict=True) if x!=y}
        require(set(changes)<=rates and all(y==1.0 for y in changes.values()),"unexpected column or value")
        if changes:
            edits.append(dict(table="Monster",id=row[0],set=changes))
            for key,val in changes.items():row[fields.index(key)]=val
    require(original==variant and sum(len(e["set"]) for e in edits)==304,"incomplete conversion")
    print(len(edits),"monsters, 304 changed fields, all tables match the signed original")
    return dict(schema=1,edits=edits)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("stock",type=Path)
    p.add_argument("zip",type=Path)
    p.add_argument("--write",action="store_true")
    a=p.parse_args()
    delta=derive(a.stock,a.zip,read(HERE.parent/"sources.json")["entries"][HERE.name])
    target=HERE/"content/drops.json"
    if a.write:write(target,delta)
    require(read(target)==delta,"package no longer reproduces upstream")
