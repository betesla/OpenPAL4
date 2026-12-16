"""Produce a paired contact sheet for each measured EFT or HEF from actual captures.

The low-frequency RGB score is for triage, not a correctness verdict. No
registration, exposure adjustment or replacement of missing frames is done.
"""

import argparse
import csv
import json
from collections import Counter
from html import escape
from pathlib import Path
from urllib.parse import quote

from PIL import Image, ImageChops, ImageDraw, ImageFont

if __package__:
    from .effect_compare import TIMES, add_sampling_option, collect, generate
else:
    from effect_compare import TIMES, add_sampling_option, collect, generate


if __package__:
    from .effect_verification import MIN_RGB, camera_errors, rgb_sum, similarity
else:
    from effect_verification import MIN_RGB, camera_errors, rgb_sum, similarity


def compare(a, b):
    """Absolute error against brighter channel, pooled over 10x10 blocks."""
    if a.size != b.size:
        raise ValueError("capture extents differ")
    size = tuple(max(1, n // 10) for n in a.size)
    x, y = (im.resize(size, Image.Resampling.BOX) for im in (a, b))
    return rgb_sum(ImageChops.difference(x, y)), rgb_sum(ImageChops.lighter(x, y))


def sheet(root, e):
    name = e["id"]
    paths = (root / e.get("prefix", "") / "original" / name,
             root / e.get("prefix", "") / "vk" / name)
    canvas = Image.new("RGB", (976, 80 + len(e["frames"]) * 392), "#10161c")
    draw = ImageDraw.Draw(canvas)
    title = ImageFont.load_default(size=22)
    caption = ImageFont.load_default(size=16)
    draw.text((12, 9), name, font=title, fill="#ffdb98")
    draw.text((12, 43), "01   PAL4.exe   /   original", font=caption, fill="#bdebd8")
    draw.text((500, 43), "02   VK   /   Vulkan", font=caption, fill="#acccff")
    error = scale = count = one_side = 0
    energy = [0, 0]
    peak = [0, 0]
    peak_at = [None, None]
    strongest, preview = -1, 0
    scores = []
    for i, frame in enumerate(e["frames"]):
        y = 78 + i * 392
        images = []
        scores.append(None)
        for j, key in enumerate(("left", "right")):
            x = 8 + j * 488
            ms = frame["vk_ms"] if j else frame["at"]
            state = frame[key]
            label = f"{ms if ms is not None else '?'} ms    {state}"
            draw.text((x + 4, y), label, font=caption, fill="#d2dce3")
            filename = str(frame["ms"]) + (".bmp" if j else ".png")
            if state in ("missing", "broken"):
                draw.rectangle((x, y + 23, x + 479, y + 382), fill="#222d39")
                draw.text(
                    (x + 18, y + 183),
                    "No capture: " + state,
                    font=caption,
                    fill="#ffb988",
                )
                continue
            with Image.open(paths[j] / filename) as source:
                rgb = source.convert("RGB")
            images.append(rgb)
            canvas.paste(rgb.resize((480, 360), Image.Resampling.LANCZOS), (x, y + 23))
        total = sum(map(rgb_sum, images))
        if total > strongest:
            strongest, preview = total, i
        if len(images) == 2 and frame["at"] is not None:
            a, b = compare(*images)
            if frame["right"] != "unknown" and "visible" in (frame["left"], frame["right"]):
                scores[-1] = similarity(*images)
            error += a
            scale += b
            count += 1
            one_side += (frame["left"] == "visible") != (frame["right"] == "visible")
            for side, rgb in enumerate(images):
                signal = rgb_sum(rgb)
                energy[side] += signal
                if signal > peak[side]:
                    peak[side] = signal
                    peak_at[side] = frame["ms"]
    dest = root / "sheets" / e.get("prefix", "") / (name + ".png")
    dest.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dest, compress_level=2)
    top = 78 + preview * 392
    preview_dest = root / "preview" / e.get("prefix", "") / dest.name
    preview_dest.parent.mkdir(parents=True, exist_ok=True)
    canvas.crop((0, top, 976, top + 386)).resize(
        (488, 193), Image.Resampling.LANCZOS
    ).save(preview_dest)
    if e["error"] or e["broken"]:
        category = "采集异常"
    elif count != len(e["frames"]) or e["unknown"]:
        category = "缺帧或计时"
    elif e["leftEmpty"] and e["rightEmpty"]:
        category = "双侧未见画面"
    elif e["leftEmpty"]:
        category = "仅 VK 有画面"
    elif e["rightEmpty"]:
        category = "仅原版有画面"
    elif not e["pairs"]:
        category = "可见时间不重合"
    else:
        category = "有共同可见帧"
    comparable = [s for s in scores if s is not None]
    synced = sum(s is not None and f["synced"] for f, s in zip(e["frames"], scores))
    minimum = min(comparable, default=None)
    gate = "无有效图"
    if comparable:
        gate = "仅参考"
        if (synced == len(comparable) and count == len(scores)
                and all(f["synced"] for f in e["frames"])
                and not e.get("desync") and not e["broken"] and not e["unknown"] and not e["error"]):
            gate = "达标" if minimum >= MIN_RGB else "未达标"
    camera = None
    if (category == "双侧未见画面" and count and all(
            f["synced"] and f["tri"] == "0" and int(f.get("cameras") or 0) > 0
            for f in e["frames"])):
        camera = camera_errors(*paths)
    return {
        "id": name,
        "type": e["kind"],
        "fixture": e.get("fixture", ""),
        "pose_steps": camera[0] if camera else None,
        "eye_error": camera[1] if camera else None,
        "forward_error": camera[2] if camera else None,
        "scores": scores,
        "min_rgb": minimum,
        "worst_ms": next((f["at"] for f, score in zip(e["frames"], scores)
                          if score is not None and score == minimum), None),
        "desync": e.get("desync", ""),
        "rgb_frames": len(comparable),
        "synced": synced,
        "gate": gate,
        "category": category,
        "samples": count,
        "expected": len(e["frames"]),
        "last_tick": e.get("retired"),
        "visible_pairs": e["pairs"],
        "unilateral": one_side,
        "rgb_delta": round(error / scale, 4) if scale else None,
        "vk_rgb_ratio": round(energy[1] / energy[0], 4) if energy[0] else None,
        "original_peak_ms": peak_at[0],
        "vk_peak_ms": peak_at[1],
        "error": e["error"],
        "file": "sheets/" + e.get("prefix", "") + dest.name,
        "prefix": e.get("prefix", ""),
        "preview_ms": e["frames"][preview]["ms"],
    }


def overview(root, rows):
    content = [
        """<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>仙剑四 · 特效速览</title>
<style>
body{background:#0f151d;color:#edf3fa;font:15px/1.6 system-ui,sans-serif;margin:2vw}
nav{position:sticky;top:0;background:#0f151df5;padding:10px 0;z-index:1}
a{color:#8bd7ef;text-decoration:none;margin-right:14px}a:hover{text-decoration:underline}
section{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(420px,100%),1fr));gap:16px}
article{background:#19222c;padding:12px;border-radius:9px}img{display:block;width:100%}
h2{scroll-margin-top:100px}small{color:#b4c3d3}b{color:#ffdc9f}
</style><h1>特效速览 · 左原版 PAL4.exe / 右 VK</h1>
<p>每项选取两侧 RGB 总量合计最高的同一采样点，按组内 RGB 差异降序展示。点击图片看全部对照，点击编号进入同步复核。灰色占位表示未采到，并非实际黑屏。</p>
<nav><a href="index.html">同步复核</a>"""
    ]
    groups = Counter(r["category"] for r in rows)
    for i, (title, count) in enumerate(groups.items()):
        content.append(f'<a href="#g{i}">{title} {count}</a>')
    content.append("</nav>")
    for i, title in enumerate(groups):
        content.append(f'<h2 id="g{i}">{title}</h2><section>')
        for r in rows:
            if r["category"] != title:
                continue
            key = quote(r["id"], safe="")
            info = escape(r["error"]) or (
                "RGB 差异 {:.1%}".format(r["rgb_delta"])
                if r["rgb_delta"] is not None
                else "无有效分母"
            )
            content.append(f"""<article><a href="index.html#{key}"><b>{escape(r["id"])}</b></a>{r["preview_ms"]} ms
<a href="sheets/{r['prefix']}{key}.png"><img src="preview/{r['prefix']}{key}.png" loading="lazy" width="488" height="193" style="height:auto" alt="原版与 VK 对照"></a>
<small>{info} · 共同可见 {r["visible_pairs"]}/{r["expected"]} · {r["gate"]}</small></article>""")
        content.append("</section>")
    (root / "overview.html").write_text("".join(content) + "</html>", encoding="utf-8")


def export(inventory, root, times=TIMES, *, verify=None):
    (root / "preview").mkdir(exist_ok=True)
    (root / "sheets").mkdir(exist_ok=True)
    rows = []
    for entry in collect(inventory, root, times):
        if not entry.get("frames"):
            continue
        row = sheet(root, entry)
        if verify:
            verify(root, entry, row)
        rows.append(row)
    rows.sort(key=lambda r: (r["category"], -(r["rgb_delta"] or 0), r["id"]))
    with (root / "comparison.csv").open(
        "w", newline="", encoding="utf-8-sig"
    ) as output:
        writer = csv.DictWriter(output, fieldnames=[k for k in rows[0] if not k.endswith("scores")] if rows else ["id", "type", "fixture"], extrasaction="ignore")
        writer.writeheader()
        writer.writerows(rows)
    (root / "metrics.json").write_text(
        json.dumps(rows, ensure_ascii=False), encoding="utf-8"
    )
    print(Counter(r["category"] for r in rows))
    overview(root, rows)
    generate(inventory, root, {(r["type"], r["id"]): r for r in rows}, times)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inventory", type=Path, required=True)
    parser.add_argument("--root", type=Path, required=True)
    add_sampling_option(parser)
    args = parser.parse_args()
    export(args.inventory, args.root, args.times)
