"""Score actual PAL4 and VK battle scenery without awarding background credit to particles."""
import argparse
import csv
import json
from html import escape
from pathlib import Path
from urllib.parse import quote

from PIL import Image, ImageChops

if __package__:
    from .effect_compare import SYNC_TIMES
    from .effect_original_stage import SIGNAL_EFFECTS
    from .effect_sheets import export
    from .effect_verification import MIN_RGB, camera_errors, rgb_sum, similarity
else:
    from effect_compare import SYNC_TIMES
    from effect_original_stage import SIGNAL_EFFECTS
    from effect_sheets import export
    from effect_verification import MIN_RGB, camera_errors, rgb_sum, similarity

WORLD = "CombatWorld/M01"


def signal_similarity(left, right, base_left, base_right):
    # Treat positive and negative changes as distinct channels. Equal but
    # opposite changes must score zero; unchanged background receives no vote.
    overlap = total = 0
    for x, y in ((ImageChops.subtract(left, base_left), ImageChops.subtract(right, base_right)),
                 (ImageChops.subtract(base_left, left), ImageChops.subtract(base_right, right))):
        overlap += rgb_sum(ImageChops.darker(x, y))
        total += rgb_sum(ImageChops.lighter(x, y))
    return overlap / total if total else None


def rgb(path):
    with Image.open(path) as frame:
        if frame.size != (800, 600):
            raise ValueError(f"unexpected scene image dimensions: {path}")
        return frame.convert("RGB")


def percent(value):
    return "—" if value is None else f"{value:.2%}"


def verify(root, entry, row):
    name = entry["id"]
    original, vk = root / "original" / name, root / "vk" / name
    row.update(scene=WORLD, scene_min=row["min_rgb"], signal_min=None, signal_scores=[],
               control_rgb=None, scene_kind="实景特效" if name in SIGNAL_EFFECTS else "镜头")
    camera = camera_errors(original, vk)
    valid = row["gate"] in ("达标", "未达标") and camera is not None
    if camera:
        row.update(pose_steps=camera[0], eye_error=camera[1], forward_error=camera[2])
    note = [f"全帧最低 {percent(row['scene_min'])}"]
    if name in SIGNAL_EFFECTS and valid:
        a, b = rgb(original / "control.png"), rgb(vk / "control.bmp")
        row["control_rgb"] = similarity(a, b)
        for f in entry["frames"]:
            key = str(f["ms"])
            row["signal_scores"].append(signal_similarity(
                rgb(original / (key + ".png")), rgb(vk / (key + ".bmp")), a, b))
        score, time = min(((s, f["at"]) for s, f in zip(row["signal_scores"], entry["frames"])
                           if s is not None), default=(None, None))
        row["signal_min"] = score
        note.append(f"特效净变化最低 {percent(score)}")
        valid = (score is not None and row["control_rgb"] is not None
                 and row["control_rgb"] >= MIN_RGB)
        if valid and score < row["min_rgb"]:
            row["min_rgb"], row["worst_ms"] = score, time
    elif name not in SIGNAL_EFFECTS:
        # Do not certify a camera if a scheduled view contains no scenery.
        valid = valid and row["rgb_frames"] == row["expected"]
        if any(f["tri"] != "0" or int(f.get("cameras") or 0) < 1 for f in entry["frames"]):
            valid = False
    if camera:
        note.append(f"{camera[0]} 步，眼点差 {camera[1]:.4g}，朝向差 {camera[2]:.4g}")
    row["scene_note"] = " · ".join(note)
    if valid:
        row["gate"] = "达标" if row["min_rgb"] >= MIN_RGB else "未达标"
    elif row["gate"] in ("达标", "未达标"):
        row["gate"] = "仅参考"


def report(root):
    meta = json.loads((root / "fixture/scene.json").read_text(encoding="utf-8"))
    if meta.get("scene") != WORLD:
        raise ValueError("expected retail M01 stage")
    names = (root / "order.txt").read_text(encoding="ascii").splitlines()
    if not names or len(names) != len(set(names)):
        raise ValueError("expected unique scene cues")
    inventory = root / "inventory.json"
    inventory.write_text(json.dumps(dict(effects=[
        dict(id=name, type="eft", file=name + ".eft") for name in names
    ])), encoding="utf-8")
    export(inventory, root, SYNC_TIMES, verify=verify)


def overview(results, out):
    rows = []
    for item, page in results.values():
        if item["scene"] != WORLD or not item.get("scene_kind"):
            continue
        rows.append([item["id"], item["scene_kind"], item.get("gate", "未同步"), percent(item["scene_min"]),
                     percent(item["signal_min"]), item["worst_ms"], item["pose_steps"],
                     f"{item['synced']}/{item['rgb_frames']}",
                     page.resolve().as_uri() + "#" + quote(item["id"], safe="")])
    rows.sort(key=lambda row: (row[2] == "达标", row[1], row[0]))
    headers = ["特效", "类别", "实景验收", "全帧最低", "特效净变化最低", "最低帧 (ms)", "更新步数", "同步/有效帧", "实拍"]
    with (out / "scenes.csv").open("w", newline="", encoding="utf-8-sig") as stream:
        writer = csv.writer(stream)
        writer.writerow(headers)
        writer.writerows(rows)
    count = sum(row[2] == "达标" for row in rows)
    html = ["""<!doctype html><html lang="zh-CN"><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>PC VK · M01 实景验收</title>
<style>body{background:#101720;color:#d6e3ee;font:15px/1.6 system-ui;margin:3vw}
main{max-width:1180px;margin:auto}a{color:#89d6fc}b{color:#83ecc8}em{color:#ffb481}
table{width:100%;border-collapse:collapse}td,th{text-align:right;padding:9px;border-bottom:1px solid #344251}
td:first-child,th:first-child{text-align:left}th{position:sticky;top:0;background:#1c2b39}tr:hover{background:#1a2734}
p{color:#b4c6d9}</style><main><a href="progress.html">全部特效进度</a>　<a href="scenes.csv">下载本表</a>""",
            f"<h1>M01 战斗场景 · {count} / 42 达标</h1>",
            "<p>点击编号查看原版 PAL4.exe 和 PC VK，默认定位最低帧（*）。38 项镜头按实景全帧判定；4 项特效另比较各自背景上新增和减弱的 RGB，"
            "两项均须 ≥90%。同帧、双随机状态逐步一致，取最低有效帧，不对齐图片，不给黑底加分。时间为实际经过毫秒。</p>",
            "<table><thead><tr>" + "".join(f"<th>{v}</th>" for v in headers[:-1]) + "</tr></thead><tbody>"]
    for row in rows:
        tag = "b" if row[2] == "达标" else "em"
        html.append(f'<tr><td><a href="{escape(row[-1])}">{escape(row[0])}</a></td>'
                    f'<td>{row[1]}</td><td><{tag}>{escape(row[2])}</{tag}></td>'
                    + "".join(f"<td>{escape(str(v)) if v is not None else '—'}</td>" for v in row[3:-1])
                    + "</tr>")
    (out / "scenes.html").write_text("".join(html) + "</tbody></table></main></html>", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    report(parser.parse_args().root)
