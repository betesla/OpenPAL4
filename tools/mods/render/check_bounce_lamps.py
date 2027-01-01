"""Check real directional audit lines; never substitutes for a paired visual run."""
import argparse,json,re
from pathlib import Path

FIELDS=("bouncePointLights","bouncePointQueries","bouncePointOccluded","bouncePointDynamic","bouncePointContributions","bounceProxyOcclusions")

def inspect(text,mode,require_occlusion=False):
 if mode not in ("query","raster"):raise ValueError("invalid mode")
 rows=[]
 for line in text.splitlines():
  match=re.search(r"directional bounce requested=(query|raster) shader=(rayQueryEXT|raster)\b(.*)",line)
  if not match:continue
  requested,shader,tail=match.groups()
  values={k:int(v) for k,v in re.findall(r"([A-Za-z][A-Za-z0-9]*)=(\d+)",tail)}
  if any(k not in values for k in FIELDS):continue
  expected="rayQueryEXT" if mode=="query" else "raster"
  if shader!=expected:continue
  if mode=="raster" and any(values[k] for k in ("bouncePointQueries","bouncePointOccluded","bouncePointDynamic")):
   raise ValueError("raster line claims hardware ray counters")
  if not (0<=values["bouncePointDynamic"]<=values["bouncePointOccluded"]<=values["bouncePointQueries"]):
   raise ValueError("invalid bounded ray counters")
  rows.append(values)
 if not rows:raise ValueError("no audited bounce reports for requested path")
 totals={k:sum(row[k] for row in rows) for k in FIELDS}
 if not totals["bouncePointLights"] or not totals["bouncePointContributions"]:raise ValueError("no observed lamp reflection contribution")
 if mode=="query" and not totals["bouncePointQueries"]:raise ValueError("no point visibility ray query")
 occlusion="bouncePointOccluded" if mode=="query" else "bounceProxyOcclusions"
 if require_occlusion and not totals[occlusion]:raise ValueError("no observed point occlusion")
 return {"mode":mode,"reports":len(rows),"sampledCounters":totals,
         "note":"Audit counters alone do not prove matched camera, movement response, image quality or performance."}

def main():
 p=argparse.ArgumentParser();p.add_argument("log",type=Path);p.add_argument("--mode",choices=("query","raster"),required=True);p.add_argument("--require-occlusion",action="store_true");a=p.parse_args()
 print(json.dumps(inspect(a.log.read_text(encoding="utf8",errors="replace"),a.mode,a.require_occlusion),indent=2))
if __name__=="__main__":main()
