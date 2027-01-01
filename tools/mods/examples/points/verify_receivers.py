"""Validate completed directional counters, not TLAS caster hits or draw requests."""
import argparse
from pathlib import Path
import re

def check(lines, mode, target, body, shadow):
    tag = "directional " + ("points " if target == "points" else "") + "requested="
    rows = [dict(re.findall(r"(\w+)=(\S+)", "requested=" + line.split(tag, 1)[1]))
            for line in lines if tag in line]
    if not rows:
        raise ValueError(target + ": no completed frames")
    expected = "rayQueryEXT" if mode == "query" else "raster"
    requested = "raster" if mode == "raster" else "query"
    name = "pointQueries" if target == "points" else "gpuQueries"
    if mode == "query":
        # Startup without a complete TLAS may legitimately use a raster slot.
        rows = [x for x in rows if x.get("shader") == expected]
    if not rows or any(x.get("shader") != expected or x.get("requested") != requested for x in rows):
        raise ValueError(target + ": wrong requested/actual shader")
    for x in rows:
        if not {name, "skinLit", "objectLit", "softHulls", "softOcclusions"} <= x.keys():
            raise ValueError(target + ": missing completed GPU audit counters")
        if expected == "raster" and int(x[name]):
            raise ValueError(target + ": raster reported actual rays")
        if mode == "query" and (int(x["softHulls"]) or int(x["softOcclusions"])):
            raise ValueError(target + ": RT reported proxy occlusion")
    for part in body:
        if not any(int(x[part+"Draws"]) > 0 and int(x[part+"Lit"]) > 0 and
                   (mode != "query" or int(x[name]) > 0) for x in rows):
            raise ValueError(target + ": no completed receiver samples on " + part)
    if shadow:
        hits = "pointHits" if target == "points" else "gpuHits"
        if mode == "query":
            passed = any(int(x[hits]) > 0 and int(x[name]) > 0 for x in rows)
        else:
            passed = any(0 < int(x["softHulls"]) <= 8 and int(x["softOcclusions"]) > 0 for x in rows)
        if not passed:
            raise ValueError(target + ": no shadow samples")
    print(target, mode, {part: max(int(x[part+"Lit"]) for x in rows) for part in body},
          "peakProxyOcclusions", max(int(x["softOcclusions"]) for x in rows))

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("gpu", type=Path)
    p.add_argument("--mode", choices=["query", "fallback", "raster"], required=True)
    p.add_argument("--lights", nargs="+", choices=["sun", "points"], default=["sun", "points"])
    p.add_argument("--body", nargs="+", choices=["skin", "object"], default=["skin", "object"])
    p.add_argument("--shadow", action="store_true")
    args = p.parse_args()
    log = args.gpu.read_text("utf8", errors="replace").splitlines()
    try:
        for light in args.lights:
            check(log, args.mode, light, args.body, args.shadow)
    except (KeyError, ValueError) as e:
        raise SystemExit(str(e))
