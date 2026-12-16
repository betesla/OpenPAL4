"""Merge PAL4 FX batches by type/stem, without discarding issue-level decisions."""

import argparse
import csv
import json
from collections import Counter, defaultdict
from datetime import datetime
from html import escape
from pathlib import Path
from urllib.parse import quote

STATES = ("待修复", "待复测", "缺资源", "需场景", "仅镜头", "已修复", "未复现", "对照项", "已达标")
HEADERS = ("特效文件", "处理状态", "RGB验收", "最低相似度", "同步/有效帧", "采集情况", "问题记录", "证据")

class ProgressRows(list):
    """Rows retain independent metrics; scene results are a separate dimension."""
    def __init__(self, rows, scene_results):
        super().__init__(rows)
        self.scene_results = scene_results


def read_issues(file, known):
    issues = defaultdict(list)
    keys = set()
    with file.open(encoding="utf-8-sig", newline="") as source:
        for row in csv.DictReader(source):
            key = (row["file"].casefold(), row["issue"].strip().casefold())
            if key in keys or not key[1] or key[0] not in known:
                raise ValueError(f"duplicate or unknown issue: {key}")
            if row["status"] not in STATES or not row["evidence"].strip():
                raise ValueError(f"invalid issue record: {key}")
            keys.add(key)
            issues[key[0]].append(row)
    return issues


def progress(inventory, ledger, batches, hef_context=None):
    effects = json.loads(inventory.read_text(encoding="utf-8-sig"))["effects"]
    files = {e["file"].casefold(): e for e in effects}
    if len(files) != len(effects):
        raise ValueError("duplicate inventory file")
    issues = read_issues(ledger, files)
    hooks = {}
    if hef_context:
        data = json.loads(hef_context.read_text(encoding="utf-8"))
        if data["schema"] != "pal4-hef-context-v1":
            raise ValueError("unknown HEF context format")
        for entry in data["effects"]:
            key = entry["id"].casefold() + ".hef"
            if key not in files or key in hooks:
                raise ValueError(f"duplicate or unknown HEF: {key}")
            hooks[key] = entry
    captures = {}
    scene_captures = {}
    for batch in batches:
        seen = set()
        for row in json.loads((batch / "metrics.json").read_text(encoding="utf-8")):
            kind = row.get("type", "eft").casefold()
            if kind not in ("eft", "hef"):
                raise ValueError(f"unknown sample type in {batch}: {kind}")
            is_scene = bool(row.get("scene"))
            if (kind == "hef" or is_scene) and row.get("gate") in ("达标", "未达标"):
                row = dict(row)
                samples, expected = row.get("samples", 0), row.get("expected", 0)
                synced, valid = row.get("synced", 0), row.get("rgb_frames", 0)
                if not (expected > 0 and samples == expected and valid > 0 and synced == valid
                        and row.get("min_rgb") is not None
                        and not row.get("desync") and not row.get("error")
                        and row.get("category") != "采集异常"):
                    row["gate"] = "仅参考"
                else:
                    row["gate"] = "达标" if row["min_rgb"] >= .90 else "未达标"
            key = row["id"].casefold() + "." + kind
            unique = (key, is_scene)
            if unique in seen or key not in files:
                raise ValueError(f"duplicate or unknown sample in {batch}: {key}")
            seen.add(unique)
            destination = scene_captures if is_scene else captures
            # A partial retake must not overwrite a completed measurement.
            prior = destination.get(key)
            if (prior and prior[0].get("gate") in ("达标", "未达标")
                    and row.get("gate") not in ("达标", "未达标")):
                continue
            destination[key] = (row, batch / "index.html")
    rows = []
    for key, effect in files.items():
        records = issues[key]
        notes = "；".join(f"{i['issue']} · {i['status']}：{i['evidence']}" for i in records)
        state = next((s for s in STATES if any(i["status"] == s for i in records)), "")
        metric, page = captures.get(key, ({}, None))
        category = metric.get("category", "未采集")
        gate = metric.get("gate", "未同步")
        if effect["type"] == "hef":
            state = state or ({"达标": "已达标", "未达标": "待修复",
                               "仅参考": "待复拍"}.get(gate, "待挂接") if page else "待挂接")
            if gate == "未达标":
                state = "待修复"
            fixture = metric.get("fixture")
            if fixture:
                notes = "；".join(filter(None, (notes, "实测治具：" + fixture)))
            hook = hooks.get(key)
            if hook:
                example = hook.get("example")
                if hook["state"] == "candidate" and example:
                    if page is None:
                        category = "已有候选，未实拍"
                    detail = f"静态挂点：{example['role']} / {example['equipment']}"
                    recipe = next((r.get("recipe") for r in hook["routes"]
                                   if example in r["contexts"]), None)
                    if recipe:
                        detail += " / 注灵：" + recipe
                    notes = "；".join(filter(None, (notes, detail)))
                else:
                    detail = "无装备或配方引用" if not hook["routes"] else "挂点不兼容"
                    if page is None:
                        category = detail
                    else:
                        notes = "；".join(filter(None, (notes, detail)))
        elif not state:
            state = {"达标": "已达标", "未达标": "待修复", "仅参考": "待复拍"}.get(
                gate, "待核实" if category != "有共同可见帧" else "待验收")
        detail = metric.get("desync") or ""
        if gate == "无有效图" and metric.get("pose_steps"):
            if state == "待核实":
                state = "仅镜头"
            category = "镜头轨迹，无独立画面"
            detail = (f"同帧双随机流 {metric['pose_steps']} 步，最大分量差："
                      f"眼点 {metric['eye_error']:.5g} / 单位朝向 {metric['forward_error']:.5g}。"
                      "独立测试仅比较轨迹")
        if gate == "未达标" and metric.get("worst_ms") is not None:
            detail = f"最低帧 {metric['worst_ms']} ms"
        if detail:
            notes = "；".join(filter(None, (detail, notes)))
        if metric.get("error") or category == "采集异常":
            state = "采集异常"
        scene_metric, scene_page = scene_captures.get(key, ({}, None))
        if scene_page:
            scene_gate = scene_metric.get("gate", "未同步")
            if scene_gate == "未达标":
                state = "待修复"
            elif scene_gate == "达标" and state in ("仅镜头", "需场景"):
                state = "已达标"
            scene_detail = f"实景 {scene_metric['scene']}：{scene_gate}"
            if scene_metric.get("scene_note"):
                scene_detail += "，" + scene_metric["scene_note"]
            if scene_gate == "未达标" and scene_metric.get("worst_ms") is not None:
                scene_detail += f"，最低帧 {scene_metric['worst_ms']} ms"
            notes = "；".join(filter(None, (notes, scene_detail)))
        minimum = metric.get("min_rgb")
        score = "—" if minimum is None else f"{minimum:.2%}"
        if minimum is not None and 0.99995 <= minimum < 1:
            score = f"{minimum:.4%}" if minimum < 0.9999995 else ">99.9999%"
        count = f"{metric['synced']}/{metric['rgb_frames']}" if "synced" in metric else "—"
        link = page.resolve().as_uri() + "#" + quote(effect["id"], safe="") if page else ""
        rows.append((effect["file"], state, gate, score, count, category, notes, link))
    return ProgressRows(sorted(rows, key=lambda row: (
        row[1] != "待修复", row[2] != "未达标", row[1] != "待复测", row[1], row[0].casefold()
    )), scene_captures)


def render(rows, out):
    out.mkdir(parents=True, exist_ok=True)
    with (out / "progress.csv").open("w", newline="", encoding="utf-8-sig") as target:
        writer = csv.writer(target)
        writer.writerow(HEADERS)
        writer.writerows(rows)
    states = Counter(row[1] for row in rows)
    gates = Counter(row[2] for row in rows)
    eft_rows = [row for row in rows if row[0].lower().endswith(".eft")]
    hef_rows = [row for row in rows if row[0].lower().endswith(".hef")]
    eft_gates = Counter(row[2] for row in eft_rows)
    hef_gates = Counter(row[2] for row in hef_rows)
    markup = ["""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>仙剑四 · VK 特效进度</title><style>
body{font:15px/1.6 system-ui;color:#dfe8f3;background:#101720;margin:2vw}
a{color:#89d6fc;text-decoration:none}p{color:#b4c6d9}nav{display:flex;gap:12px;flex-wrap:wrap}
input,select{padding:8px;background:#202c3c;border:1px solid #455369;border-radius:6px;color:inherit}
table{width:100%;border-collapse:collapse;font-size:14px}td,th{text-align:left;padding:10px;border-bottom:1px solid #324151}
th{background:#1e2a37;position:sticky;top:0}td:not(:nth-child(7)),th{white-space:nowrap}
tr:hover{background:#1a2734}.good{color:#75e5be}.warn{color:#ffb481}b{color:#b3e4fc}
</style><h1>PC VK · 特效追踪</h1>"""]
    stamp = datetime.now().astimezone().isoformat(sep=" ", timespec="seconds")
    markup.append(f"<p>表格更新：{stamp}　·　仅按同帧、双随机流一致的最低有效帧判定（≥90%）。</p>")
    scene_results = getattr(rows, "scene_results", {})
    if any(row.get("scene_kind") for row, _ in scene_results.values()):
        if __package__:
            from .effect_scene_comparison import overview
        else:
            from effect_scene_comparison import overview
        overview(scene_results, out)
    scene_gates = Counter(item[0].get("gate") for item in scene_results.values())
    scene_done = scene_gates["达标"] + scene_gates["未达标"]
    scene_link = '　<a href="scenes.html">实景对照</a>' if (out / "scenes.html").is_file() else ""
    if scene_results:
        # Scene measurements replace, rather than add to, an effect's
        # independent verdict in the unique-file summary.
        combined = Counter(scene_results[row[0].casefold()][0]["gate"]
                           if row[0].casefold() in scene_results else row[2] for row in rows)
        markup.append(f"<p><b>按文件去重（优先实景）：{combined['达标']} / {len(rows)} 达标</b>　"
                      f"{combined['未达标']} 项未达标。下方独立验收保留原始结果，纯镜头在黑底无独立画面。</p>")
    markup.append(f"<p>实景复核（38 项 + 4 项）：{scene_done} / 42 项完成严格验收，"
                  f"{scene_gates['达标']} 项达标、{scene_gates['未达标']} 项待修复。{scene_link}</p>")
    markup.append(f"<p>独立特效 EFT：{eft_gates['达标'] + eft_gates['未达标']} / {len(eft_rows)} 项完成严格验收，"
                  f"其中 {eft_gates['达标']} 项达标、{eft_gates['未达标']} 项待修复。"
                  f"装备挂接 HEF：{hef_gates['达标'] + hef_gates['未达标']} / {len(hef_rows)} 项完成严格验收，"
                  f"其中 {hef_gates['达标']} 项达标、{hef_gates['未达标']} 项待修复。</p>")
    markup.append(f"<b>{len(rows)} 项</b>　" + "　".join(f"{k} {v}" for k, v in states.items()))
    markup.append("<p><b>独立 RGB 验收</b>　" + "　".join(f"{k} {v}" for k, v in gates.items()) + "</p>")
    markup.append("""<p>处理状态针对已登记问题，不代表整项画面通过。RGB 验收取同一批次所有有效采样中的最低值，要求逐帧 ≥ 90%。未同步或缺帧只作参考，双黑不计分。分数 = 逐通道较小值之和 ÷ 较大值之和。点击编号查看实拍。</p>
<nav><input id="q" placeholder="编号 / 问题 / 证据">""")
    for k, label, counts in [("state", "全部状态", states), ("gate", "全部验收", gates)]:
        markup.append(f'<select id="{k}"><option value="">{label}</option>')
        markup.extend(f'<option value="{s}">{s} · {c}</option>' for s, c in counts.items())
        markup.append("</select>")
    markup.append('<span id="n"></span><button onclick="location.reload()">刷新</button>')
    if (out / "hef.html").is_file():
        markup.append('<a href="hef.html">HEF 修复前后</a>')
    if (out / "fixes.html").is_file():
        markup.append('<a href="fixes.html">同帧修复对照</a>')
    markup.append('<a href="progress.csv">下载表格</a></nav><table><thead><tr>')
    markup.extend(f"<th>{t}</th>" for t in HEADERS[:-1])
    markup.append("</tr></thead><tbody>")
    for row in rows:
        fields = list(map(escape, row))
        name, link = fields[0], fields[-1]
        scene = getattr(rows, "scene_results", {}).get(row[0].casefold())
        if scene:
            measurement, path = scene
            href = path.resolve().as_uri() + "#" + quote(measurement["id"], safe="")
            fields[6] += f'　<a href="{escape(href)}" target="_blank" rel="noopener">实景对照</a>'
        if link:
            fields[0] = f'<a href="{link}" target="_blank" rel="noopener">{name}</a>'
        markup.append("<tr>")
        for value in fields[:-1]:
            cls = "warn" if value in ("未达标", "待修复", "采集异常") else (
                "good" if value in ("达标", "已达标", "已修复") else "")
            markup.append(f'<td class="{cls}">{value}</td>')
        markup.append("</tr>")
    markup.append("""</tbody></table><script>
const $=id=>document.getElementById(id);
function show(){let count=0;for(const row of document.querySelectorAll('tbody tr')){
 row.hidden=($('state').value&&row.cells[1].textContent!==$('state').value)
 ||($('gate').value&&row.cells[2].textContent!==$('gate').value)
 ||!row.textContent.toLowerCase().includes($('q').value.trim().toLowerCase());if(!row.hidden)count++}
 $('n').textContent=count+' 项'}
const ids=['q','state','gate'],params=new URLSearchParams(location.hash.slice(1));
for(const k of ids)if(params.has(k))$(k).value=params.get(k);
document.oninput=()=>{show();for(const k of ids)params.set(k,$(k).value);
history.replaceState(null,'','#'+params)};show();
setInterval(()=>{if(!document.hidden && document.activeElement!==$('q')
  && !window.getSelection().toString())location.reload()},90000)</script></html>""")
    (out / "progress.html").write_text("".join(markup), encoding="utf-8")
    print(states, gates)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("inventory", "ledger", "out"):
        parser.add_argument("--" + arg, type=Path, required=True)
    parser.add_argument("batches", type=Path, nargs="+", help="Oldest to newest complete batches")
    parser.add_argument("--hef-context", type=Path, help="Optional static hook candidates, not RGB evidence")
    args = parser.parse_args()
    render(progress(args.inventory, args.ledger, args.batches, args.hef_context), args.out)
