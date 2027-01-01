"""Check independently captured source and renderer logs. Do not infer RT from a request."""
import argparse
from pathlib import Path
import re

def need(ok,why):
    if not ok: raise SystemExit(why)

def read(p):
    return p.read_text("utf8",errors="replace").splitlines()

def fields(line):
    return dict(reversed(re.findall(r"([A-Za-z]+)=([^ ]+)",line)))

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("runtime",type=Path)
    p.add_argument("gpu",type=Path)
    p.add_argument("--mode",choices=["query","raster","fallback","off"],required=True)
    p.add_argument("--cast",action="store_true")
    p.add_argument("--soft",action="store_true")
    p.add_argument("--moving",action="store_true")
    p.add_argument("--follow",action="store_true")
    p.add_argument("--require-hit",action="store_true")
    a=p.parse_args()
    runtime=read(a.runtime)
    draw=[fields(line) for line in read(a.gpu) if "directional points requested=" in line]
    source=[fields(line) for line in runtime if "points source combat=" in line]
    enabled=any("points mounted owner=" in line for line in runtime)
    need(not any("points rejected:" in line for line in runtime),"source or VM rejection")
    if a.mode=="off":
        need(not enabled and not draw and not source,"lights active in negative run")
        need(any("display fps_limit=" in line for line in runtime),"not a player runtime log")
        print("No light contract or draws detected")
        raise SystemExit()
    need(enabled and any(int(x["count"]) for x in source),"no active source")
    need(all(0<=int(x["count"])<=4 and 0<=int(x["rays"])<=8 for x in source),"budget")
    if a.cast:
        need(any(x["cast"]=="1" and x["combat"]=="1" and int(x["count"]) for x in source),"no attached live battle cast")
    if a.follow:
        leaders={x.get("pos") for x in source if x["leader"]=="1" and x.get("pos")}
        need(len(leaders)>=2,"no movement evidence")
    expected="raster" if a.mode=="raster" else "query"
    shader="rayQueryEXT" if a.mode=="query" else "raster"
    rows=[x for x in draw if x["requested"]==expected and x["shader"]==shader and
          int(x["draws"]) and int(x["triangles"])]
    need(rows,"no matching submitted BSP light pass")
    if a.mode!="query":
        need(not any(x["shader"]=="rayQueryEXT" or int(x.get("pointQueries",0)) for x in draw),"unexpected ray traversal")
    counters=[x for x in rows if "pointQueries" in x]
    if counters:need(any(int(x["pointContributions"]) for x in counters),"all samples out of range")
    for name,required in (("pointQueries",a.mode=="query"),("pointHits",a.require_hit),
                          ("pointMovingHits",a.moving),("pointPenumbra",a.soft)):
        if required:need(any(int(x[name])>0 for x in counters),"no GPU evidence: "+name)
    for x in counters:
        need(0<=int(x["pointMovingHits"])<=int(x["pointHits"])<=int(x["pointQueries"]),"impossible ray counts")
    print("submitted",len(rows),"audited",len(counters),"last",rows[-1])
