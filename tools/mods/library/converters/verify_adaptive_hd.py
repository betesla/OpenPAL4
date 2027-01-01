"""Offline validation of either converter output, including the atlas transfer."""
from pathlib import Path
import argparse
import io
import json
from PIL import Image
from adaptive_hd import ID, digest, atlas, check

p=argparse.ArgumentParser()
p.add_argument("out",type=Path)
args=p.parse_args()
out=args.out
root=out/ID
resources=json.loads((root/"mod.json").read_bytes())["resources"]
doc=json.loads((root/resources["render/quality/atlas"]).read_bytes())
rows={(member,tuple(rect)):(name,target) for member,rect,name,target in doc["items"]}
check(len(rows)==len(doc["items"])==1513,"crop count")
inline=any(key.startswith("vfs/") for key in resources)
prefix="vfs/" if inline else "stream/"
cache={}
def read(key):
    f=root/resources[prefix+key]
    if inline:return f.read_bytes()
    desc=json.loads(f.read_bytes())
    buf=bytearray()
    for code in desc["chunks"]:
        chunk=out/"store"/code
        check(len(code)==64 and digest(chunk)==code,code)
        buf.extend(chunk.read_bytes())
    check(len(buf)==desc["size"],key)
    return buf
def crop(im,rect):
    x,y,w,h=rect
    check(x>=0 and y>=0 and w>0 and h>0 and x+w<=im.width and y+h<=im.height,rect)
    return im.crop((x,y,x+w,y+h))
count=0
for xml in sorted((out/"stock"/"imagesets").glob("*.imageset")):
    member,source=atlas(xml)
    picture,hd=atlas(out/"hd"/"imagesets"/xml.name)
    file=next(f for f in (out/"hd"/"imagesets").glob("*.png") if f.name.lower()==Path(picture).name)
    cache.clear()
    with Image.open(file) as img:
        rgba=img.convert("RGBA")
        for k,old in source.items():
            path,rect=rows[member,old]
            if path not in cache:
                with Image.open(io.BytesIO(read(path))) as page:
                    cache[path]=page.convert("RGBA")
            a,b=crop(rgba,hd[k]),crop(cache[path],rect)
            check(a.size==b.size and a.tobytes()==b.tobytes(),k)
            count+=1
extra=0
if not inline:
    for section in ("quest","minimapIcon","picture"):
        for src in (out/"stock"/section).glob("*.png"):
            name=src.relative_to(out/"stock")
            check(read(name.as_posix().lower())==(out/"hd"/name).read_bytes(),name)
            extra+=1
check(count==1575 and extra==(0 if inline else 215),"source coverage")
print("verified original HD sprites:",count,"whole PNGs:",extra,"inline:",inline)
