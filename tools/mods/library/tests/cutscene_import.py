"""Offline signed catalog + stream integrity checks; never plays media."""
from pathlib import Path
import argparse,hashlib,io,json,sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'converters'))
import cutscenes as c

def rejects(fn):
    try:fn()
    except (ValueError,OSError):return
    raise AssertionError("expected rejection")

def verify_project(root,folder):
    manifest=c.load(folder/"mod.json")
    code=manifest["id"]
    records=c.load(root/(code+".audit.json"))["movies"]
    config=manifest["resources"]
    if code in c.EDITION:c.require(set(item["request"] for item in records)==set(c.REQUESTS),"incomplete set")
    for item in records:
        key="media/movie/"+item["request"]+".bik"
        route=c.load(folder/config[key])
        expected=dict(member=item["member"],codec=item["codec"])
        c.require(route=={"format":1,"sources":[expected]},"wrong movie route")
        desc=c.load(folder/config["stream/"+item["member"]])
        reader=c.BlockReader(root/"store",desc)
        width=desc["chunkSize"]
        digest=hashlib.sha256()
        for i,key in enumerate(desc["chunks"]):
            reader.seek(i*width)
            chunk=reader.read(width)
            c.require(hashlib.sha256(chunk).hexdigest()==key,"wrong block contents")
            digest.update(chunk)
        c.require(digest.hexdigest()==item["sha256"] and reader.pos==item["bytes"],"non-identical movie")
        c.require(reader.read(1)==b"","past EOF")
        if len(desc["chunks"])>=2:
            reader.seek(width-17)
            check=reader.read(48)
            reader.seek(width-17)
            c.require(check==reader.read(17)+reader.read(31),"seek across blocks")
        meta=c.inspect(reader,desc["size"],item["codec"]=="mp4" and "mp4" or "bik",code in c.EDITION)
        c.require(all(item[k]==v for k,v in meta.items()),"header changed")
        rejects(lambda:reader.seek(-1))
        rejects(lambda:reader.seek(desc["size"]+1))
        bad=dict(desc,chunks=["0"*64]+desc["chunks"][1:])
        rejects(lambda:c.BlockReader(root/"store",bad).read(1))
    return {"id":code,"members":len(records),"bytes":sum(r["bytes"]for r in records)}

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--catalog",type=Path,required=True)
    p.add_argument("--sources",type=Path,default=Path(__file__).resolve().parents[1]/"sources.json")
    p.add_argument("--out",type=Path,required=True)
    opt=p.parse_args()
    registry=c.load(opt.sources)["entries"]
    report={"signedCatalog":[],"verifiedProjects":[]}
    for code,(ext,size,sha) in c.EDITION.items():
        entry=registry[code]
        c.catalog(opt.catalog,code,entry)
        report["signedCatalog"].append(dict(id=code,version=entry["version"],zipBytes=size,zipSha256=sha))
        rejects(lambda:c.validate_entry(code,dict(entry,size=size-1)))
        files={"movies/"+k+"."+ext for k in c.REQUESTS}
        c.require(len(c.match({},files,ext))==14,"canonical mapping incomplete")
        rejects(lambda:c.match({},files-{"movies/1a."+ext},ext))
        rejects(lambda:c.match({},files,ext,{k:"movies/1a."+ext for k in c.REQUESTS}))
    rejects(lambda:c.pathkey("../bad"))
    rejects(lambda:c.pathkey("C:\\bad\\bad.mp4"))
    rejects(lambda:c.mp4(io.BytesIO(b"\0\0\0\x01ftyp"+b"\xff"*8),16))
    rejects(lambda:c.bink(io.BytesIO(bytes(44)),44))
    for project in sorted((opt.out/"projects").iterdir()):
        if project.name in (*c.EDITION,"local.movie_stream_probe"):
            report["verifiedProjects"].append(verify_project(opt.out,project))
    c.require(report["verifiedProjects"],"no available projects")
    print(json.dumps(report,ensure_ascii=False,indent=2))
if __name__=="__main__":main()
