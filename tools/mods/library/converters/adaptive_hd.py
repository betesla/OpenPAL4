"""Make a private, pixel-exact VK atlas pack from Aither's verified archive.
No DLL, scripts, original game pixels, layout code, or paths from the zip are executed.
"""
from pathlib import Path
from hashlib import sha256
import argparse
import io
import json
import re
import subprocess
import xml.etree.ElementTree as ET
import zipfile

from PIL import Image
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

ID="aither.adaptive_hd"
SOURCE="746c98bdf54918bae70ed7fd815ed4efaf6c1ec4ad0bc0f7483adef0be732a71"
KEY="9483afa680a8685dcc45a2f3287c7d732321e3b3a027aa16e1a1707d5d6575ee47c0cbd5de9f1dc3104d6b714fafe0efd5b685df5135bd6291ec5bf14b195e6f"
BLOCK=4<<20
def check(ok,why):
    if not ok: raise ValueError(why)

def digest(path):
    h=sha256()
    with path.open("rb") as f:
        for data in iter(lambda:f.read(262144),b""):h.update(data)
    return h.hexdigest()

def dump(path,doc):
    path.write_text(json.dumps(doc,ensure_ascii=False,separators=(",",":"))+"\n",encoding="utf8")

def unpack(args):
    check(digest(args.archive)==SOURCE,"wrong upstream zip")
    cpk=args.out/"aither_widescreen.cpk"
    with zipfile.ZipFile(args.archive) as archive:
        data=archive.read("mod.json")
        sig=archive.read("mod.sig")
        check(len(sig)==64,"upstream signature")
        key=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(KEY))
        key.verify(utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big")),
                   data,ec.ECDSA(hashes.SHA256()))
        meta=json.loads(data)
        check(meta["id"]==ID and meta["version"]=="0.1.1","wrong upstream mod")
        entry=next(x for x in meta["files"] if x["path"]=="gamedata/aither_widescreen.cpk")
        with archive.open(entry["path"]) as src,cpk.open("xb") as dst:
            for data in iter(lambda:src.read(262144),b""):dst.write(data)
        check(digest(cpk)==entry["sha256"],"CPK hash")
    for name,path in (("stock",args.ui),("hd",cpk)):
        subprocess.run([str(args.tool),"unpack","--source-cpk",str(path),"--output-dir",str(args.out/name)],check=True,stdout=subprocess.DEVNULL)
    return meta

def atlas(path):
    root=ET.parse(path).getroot()
    member=root.attrib["Imagefile"].lower().replace("\\","/").removeprefix("gamedata/ui/")
    check(re.fullmatch("imagesets/[a-z0-9_-]+[.]png",member),member)
    return member,{(root.attrib["Name"],x.attrib["Name"]):tuple(int(x.attrib[k]) for k in
                  ("XPos","YPos","Width","Height")) for x in root.findall("Image")}

def build(out,meta,inline=False):
    project=out/ID
    content=project/"content"
    store=out/"store"
    content.mkdir(parents=True)
    if not inline:store.mkdir()
    doc={k:meta[k] for k in ("id","version","name","author","homepage")}
    resources={"render/quality/atlas":"content/atlas.json"}
    doc.update(format=1,role="extension",hostApi="^1.0.0",
               description="原作高清 UI 图集移植，保留 VK 布局及操作方式。不含旧引擎窗口与 CEGUI 注入。",
               requires={"capabilities":["vk.render.quality@1"]},resources=resources)
    tiles={}
    blocks=set()
    audit=[]
    def emit(page,group,w,h):
        if not group:return
        sheet=Image.new("RGBA",(w,h))
        for _,src,x,y in group:sheet.paste(src,(x,y))
        buf=io.BytesIO()
        sheet.save(buf,format="PNG",compress_level=3)
        raw=buf.getvalue()
        check(len(raw)<=32<<20,"oversized texture")
        name="ui-atlas/"+ID+"/"+str(len(resources))+".png"
        chunks=[]
        for pos in range(0,len(raw),BLOCK):
            chunk=raw[pos:pos+BLOCK]
            code=sha256(chunk).hexdigest()
            chunks.append(code)
            if not inline and code not in blocks:(store/code).write_bytes(chunk)
            blocks.add(code)
        path="content/"+str(len(resources))+".json"
        if inline:
            path=path.replace(".json",".png")
            (project/path).write_bytes(raw)
            resources["vfs/"+name]=path
        else:
            dump(project/path,dict(schema=1,size=len(raw),chunkSize=BLOCK,chunks=chunks))
            resources["stream/"+name]=path
        for key,src,x,y in group:
            r=(x,y,src.width,src.height)
            check(sheet.crop((x,y,x+src.width,y+src.height)).tobytes()==src.tobytes(),page)
            tiles[key]=(name,r)
    for original in sorted((out/"stock"/"imagesets").glob("*.imageset")):
        member,old=atlas(original)
        replacement,new=atlas(out/"hd"/"imagesets"/original.name)
        check(old.keys()<=new.keys(),original)
        file=next(f for f in (out/"hd"/"imagesets").glob("*.png") if f.name.lower()==Path(replacement).name)
        with Image.open(file) as im:
            image=im.convert("RGBA")
        sprites={}
        for key,orig in old.items():
            x,y,w,h=new[key]
            check(x>=0 and y>=0 and 0<w<=4096-x and 0<h<=4096-y and x+w<=image.width and y+h<=image.height,key)
            rect=(member,orig)
            src=image.crop((x,y,x+w,y+h))
            if rect in sprites:
                check(sprites[rect].size==src.size and sprites[rect].tobytes()==src.tobytes(),key)
            sprites[rect]=src
        # Lossless shelf repacking keeps each decoded page below the existing
        # Rml atlas-cache budget, even on the Android implementation.
        x=y=row=width=0
        group=[]
        for key,src in sorted(sprites.items(),key=lambda p:(-p[1].height,-p[1].width,p[0])):
            if x+src.width>1536:
                y+=row;x=row=0
            if group and (y+src.height>1536 or src.width>1536):
                emit(original,group,width,y+row)
                group=[]
                x=y=row=width=0
            group.append((key,src,x,y))
            x+=src.width
            width=max(width,x)
            row=max(row,src.height)
        emit(original,group,width,y+row)
        audit.append(dict(archive=original.name,count=len(old),unique=len(sprites)))
    check(len(tiles)>=1500 and len(audit)==17,"unexpected UI baseline")
    pages=len(resources)-1
    if not inline:
        # Whole-image paths already go through PackageReader -> verified VFS;
        # keep the original names used by mission, minimap and gallery callers.
        for area in ("quest","picture","minimapIcon"):
            for p in sorted((out/"stock"/area).glob("*.png")):
                candidate=out/"hd"/p.relative_to(out/"stock")
                raw=candidate.read_bytes()
                check(len(raw)<BLOCK and raw.startswith(b"\x89PNG\r\n\x1a\n"),candidate)
                with Image.open(candidate) as image:
                    check(image.width<=4096 and image.height<=4096,candidate)
                    image.verify()
                key="stream/"+area.lower()+"/"+p.name.lower()
                check(key not in resources,key)
                code=sha256(raw).hexdigest()
                if code not in blocks:(store/code).write_bytes(raw)
                blocks.add(code)
                path="content/"+str(len(resources))+".json"
                dump(project/path,dict(schema=1,size=len(raw),chunkSize=BLOCK,chunks=[code]))
                resources[key]=path
    dump(content/"atlas.json",dict(format=1,items=[[m,c,n,r] for (m,c),(n,r) in sorted(tiles.items())]))
    dump(project/"mod.json",doc)
    byte_count=sum(f.stat().st_size for f in content.glob("*.png")) if inline else sum((store/d).stat().st_size for d in blocks)
    if inline:check(byte_count+(content/"atlas.json").stat().st_size+262144<64<<20,"use streamed build")
    report=dict(names=sum(g["count"] for g in audit),crops=len(tiles),pages=pages,standalone=len(resources)-1-pages,
                blocks=0 if inline else len(blocks),bytes=byte_count,sets=audit)
    dump(out/"report.json",report)
    print({k:v for k,v in report.items() if k!="sets"})

if __name__=="__main__":
    p=argparse.ArgumentParser()
    for name in ("out","archive","ui","tool"):p.add_argument("--"+name,type=Path,required=True)
    p.add_argument("--inline",action="store_true")
    args=p.parse_args()
    args.out.mkdir(parents=True,exist_ok=False)
    build(args.out,unpack(args),args.inline)
