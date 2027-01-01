"""Compare real visual.wait presentations; never substitute a nearby status sample."""
import argparse
import json
import math
from pathlib import Path
from PIL import Image, ImageChops

from receiver_replay import digest, require
from lighting_evidence import audit, gpu_samples

# World positions, unit vectors and near/far planes come directly from the player.
# No camera fitting, viewport cropping or resizing to hide a mismatch.
EPSILON = 1e-4


def read(path):
    return json.loads(path.read_bytes())


def coordinates(value, count):
    fields = [value] if count == 1 else value
    require(isinstance(fields, list) and len(fields) == count, "invalid camera vector")
    require(all(type(x) in (int, float) and math.isfinite(x) for x in fields), "nonfinite camera")
    return fields


def distance(left, right, count):
    return max(abs(x-y) for x, y in zip(coordinates(left, count), coordinates(right, count)))


def same_view(left, right):
    scene = ("world", "name", "state", "story")
    require(all(left["scene"][k] == right["scene"][k] for k in scene), "different scene or story")
    views = [row["visual"] for row in (left, right)]
    for row, view in zip((left, right), views):
        require(row["scene"]["ready"] and view["schema"] == 1 and not view["truncated"], "incomplete frame")
        require(view["camera"] and view["camera"]["source"], "missing camera")
        require(min(coordinates(view["viewport"], 2)) > 0, "invalid viewport")
    a, b = views
    c, d = a["camera"], b["camera"]
    require(c["source"] == d["source"], "different camera source")
    fields = dict(eye=3, forward=3, right=3, up=3, window=2, near=1, far=1)
    differences = {key: distance(c[key], d[key], size) for key, size in fields.items()}
    ratios = [v["viewport"][0] / v["viewport"][1] for v in views]
    differences["aspect"] = abs(ratios[0]-ratios[1])
    x, y = a.get("actor"), b.get("actor")
    require((x is None) == (y is None), "missing actor on one player")
    if x is not None:
        require(x["slot"] == y["slot"], "different actor")
        differences["actor"] = distance(x["position"], y["position"], 3)
    require(max(differences.values()) <= EPSILON, "different viewpoint")
    return differences


def local(root, name):
    path = (root / name).resolve(strict=True)
    require(path.is_relative_to(root) and path.is_file(), "image outside evidence")
    return path


def pixel_report(left, right, paths):
    rgb = []
    for row, path in zip((left, right), paths):
        with Image.open(path) as img:
            require(list(img.size) == row["visual"]["image"], "wrong capture size")
            rgb.append(img.convert("RGB"))
    if rgb[0].size != rgb[1].size:
        return {"sameSize": False}
    diff = ImageChops.difference(*rgb)
    pixels = diff.width * diff.height
    r, g, b = diff.split()
    unchanged = ImageChops.lighter(r, ImageChops.lighter(g, b)).histogram()[0]
    return {"sameSize": True, "differentPixels": pixels - unchanged,
            "meanAbsoluteChannelDelta": sum((i % 256) * n for i, n in enumerate(diff.histogram())) / (3*pixels)}


def bind(pc, android):
    meta = read(android / "receipt.json")
    require(meta["status"] == "same-frame-captured", "missing Android presentation")
    lock = read(pc / "preview.json")["lock"]
    require(lock == meta["lock"] == read(android / "last-session.json")["lockSha256"], "different lock")
    opens = [json.loads(s) for s in (pc / "hits.jsonl").read_bytes().splitlines() if s]
    require({m["lock"] for m in opens if m.get("event") == "open"} == {lock}, "not the mounted PC lock")
    require(meta["slot"] == digest(pc / "private/save/0.dat"), "different initial slot")
    desktop = [s["reply"] for s in read(pc / "samples.json")]
    require(desktop and desktop[0]["lockSha256"] == lock, "wrong PC generation")
    mobile = read(android / "samples.json")
    require(len(mobile) == meta["count"] > 0, "incomplete Android batch")
    for group in (desktop, mobile):
        require(all(x["frame"] < y["frame"] for x, y in zip(group, group[1:])), "stale frames")
    for row in mobile:
        require(row["lock"] == lock, "Android generation changed")
        image = local(android, row["image"])
        source = local(android, row["source"])
        require(source.parent == image.parent.parent and source.name == "source.bmp", "mismatched observation")
        observation = read(local(android, image.parent / "receipt.json"))
        require(all(row[k] == observation[k] for k in ("frame", "scene", "sceneSerial", "sceneFrame", "visual", "image")),
                "stale Android observation")
        with source.open("rb") as f:
            header=f.read(6)
        require(header[:2] == b"BM" and int.from_bytes(header[2:], "little") == source.stat().st_size,
                "corrupted source BMP; recapture using binary-safe ADB transfer")
        require(digest(image) == row["imageSha256"] and digest(source) == row["sourceSha256"], "capture changed")
    for left in desktop:
        if not left.get("paused") or not left.get("capture"):
            continue
        require(left["capture"] == "frame-%d.bmp" % left["frame"], "wrong PC capture")
        for right in mobile:
            try:
                errors = same_view(left, right)
            except ValueError:
                continue
            paths = [local(pc, left["capture"]), local(android, right["image"])]
            return dict(lock=lock, slot=meta["slot"], mode=meta["mode"], cameraDelta=errors,
                        scene=left["scene"], windowsFrame=left["frame"], androidFrame=right["frame"],
                        images=[dict(path=str(p), sha256=digest(p)) for p in paths],
                        pixels=pixel_report(left, right, paths))
    raise ValueError("no matching camera, scene and actor in captured presentations")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for key in ("pc", "android", "out"):
        p.add_argument("--"+key, type=lambda s: Path(s).resolve(), required=True)
    for key in ("windows", "mobile"):
        p.add_argument("--"+key, choices=("ray", "raster", "off"), required=True)
    a = p.parse_args()
    report = bind(a.pc, a.android)
    for name, path, expected in (("windows", a.pc/"stderr.txt", a.windows),
                                 ("android", a.android/"process.log", a.mobile)):
        text = path.read_text("utf8", errors="replace")
        report[name] = dict(audit=audit(text, report["mode"], expected, require_actors=True),
                            gpu=gpu_samples(text))
    report["scope"] = ("Camera, mounted lock and actor at presentation. Counters are from the whole run; "
                       "not synchronized animation, visual parity or a performance benchmark.")
    with a.out.open("x", encoding="utf8") as f:
        json.dump(report, f, ensure_ascii=False, indent=2, allow_nan=False)
    print(report)


if __name__ == "__main__":
    main()
