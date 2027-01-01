"""Read device counters without importing game data or author packing tools."""
import json
import math
import re
from statistics import median

from receiver_replay import require as check


def audit(text, tier, expect, require_actors=False):
    samples = []
    for line in text.splitlines():
        m = re.search(r"directional (bounce )?requested=(query|raster) shader=(rayQueryEXT|raster)\b(.*)", line)
        if not m:
            continue
        values = {k: int(v) for k, v in re.findall(r"\b(\w+)=(\d+)\b", m[4])}
        check(m[2] == tier and values["draws"] > 0 and values["triangles"] > 0, "unrelated or empty frame")
        samples.append((bool(m[1]), m[3], values))
    if tier == "off":
        check(not samples and expect == "off", "unexpected lighting draws")
        return {"sampledFrames": 0}
    check(samples and any(not bounce for bounce, _, _ in samples), "no primary GPU reports")
    if expect == "raster":
        check(all(shader == "raster" for _, shader, _ in samples), "unexpected hardware path")
        check(all(not v.get(k, 0) for _, _, v in samples for k in
                  ("gpuQueries", "reflectionQueries", "indirectQueries", "visibilityQueries")),
              "raster reporting ray queries")
        return {"shader": "raster", "reports": len(samples)}
    check(tier == "query" and expect == "ray", "wrong hardware expectation")
    totals = {}
    for bounce, shader, v in samples:
        if shader != "rayQueryEXT":
            continue
        chains = (("reflectionQueries", "reflectionHits", "litReflections"),
                  ("indirectQueries", "indirectHits", "litIndirect"),
                  ("visibilityQueries", "obstructions")) if bounce else (
                      ("gpuFragments", "gpuQueries", "gpuHits", "gpuDynamicHits", "gpuActorHits"),)
        for chain in chains:
            check(all(k in v for k in chain), "missing device readback for " + chain[0])
            check(all(v[k] >= v[n] for k, n in zip(chain, chain[1:])), "invalid GPU counter order")
            for k in chain:
                totals[k] = totals.get(k, 0) + v[k]
    for k in ("gpuHits", "reflectionHits", "indirectHits", "visibilityQueries"):
        check(totals.get(k, 0) > 0, "no GPU evidence for " + k)
    if require_actors:
        check(totals["gpuActorHits"] > 0, "no animated caster occlusion observed")
    return {"shader": "rayQueryEXT", "reports": len(samples), "sampledTotals": totals,
            "rasterReports": sum(s == "raster" for _, s, _ in samples)}


def gpu_samples(text):
    """Device-local usage is an estimate, not memory attributed to this mod."""
    frames = {}
    devices = set()
    paths = set()
    usage = []
    for line in text.splitlines():
        marker = "surface-gpu "
        if marker not in line:
            continue
        sample = json.loads(line.split(marker, 1)[1])
        check(sample["schema"] == 1, "unexpected GPU sample schema")
        devices.add((sample["vendor"], sample["device"]))
        paths.add(sample["rayQueryDevice"])
        seq = sample["sceneSequence"]
        ms = sample["sceneGpuMs"]
        if ms is not None:
            check(sample["timestamps"] and math.isfinite(ms) and ms >= 0, "bad GPU clock")
            if seq:
                frames[seq] = ms
        size = sample["estimatedUsageBytes"]
        if size is not None:
            check(isinstance(size, int) and size >= 0, "bad memory estimate")
            usage.append(size)
    check(len(devices) <= 1, "different graphics devices in the same replay")
    return dict(device=next(iter(devices), None), rayStatus=sorted(paths),
                measuredScenes=len(frames), medianSceneGpuMs=median(frames.values()) if frames else None,
                maxSampledDeviceUsageBytes=max(usage, default=None))
