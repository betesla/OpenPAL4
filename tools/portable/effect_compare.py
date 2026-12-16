"""Build a local, network-free PAL4.exe / VK review page. Re-run after adding captures."""

import argparse
import csv
import json
import math
from pathlib import Path

from PIL import Image

if __package__:
    from .effect_verification import alignment
else:
    from effect_verification import alignment

TIMES = (100, 300, 600, 1000, 1500, 2500, 4000)
# Keep these targets on exact ticks of the VK capture's 60 Hz clock.
EXTENDED_TIMES = (
    100, 200, 300, 400, 600, 800, 1000, 1500, 2500, 3000, 3300, 3500,
    3700, 3800, 3900, 4000, 4100, 4200, 4400, 5000, 5500, 6000, 6500,
)


# Each time is floor(simulation tick * 1000 / 60). Match the VK probe.
MOTION_TIMES = tuple(t * 1000 // 60 for t in (
    *range(45, 88), 90, 96, *range(192, 271, 3)
))


SYNC_TIMES = (100, 300, 600, 800, 900, 950, 1000, 1050, 1100, 1200, 1300,
              1500, 2500, 3000, 3250, 3350, 3500, 3700, 3800, 3900, 4000)


# Extra windows for short flashes and delayed tasks. Use the 7.5 s fixture.
DETAIL_TIMES = tuple(sorted(set(SYNC_TIMES + (
    425, 450, 475, 500, 525, 550, 1750, 1800, 1850, 1900, 1950,
    4100, 4200, 4350, 4400, 4500, 4600, 4650, 4750, 4800, 4900,
    5000, 5100, 5250, 5500, 6000, 6500,
))))


def add_sampling_option(parser):
    group = parser.add_mutually_exclusive_group()
    parser.set_defaults(times=TIMES)
    group.add_argument("--extended", dest="times", action="store_const",
                       const=EXTENDED_TIMES, help="Use 23 samples through 6500 ms")
    group.add_argument("--sync", dest="times", action="store_const",
                       const=SYNC_TIMES, help="Use targets for original-clock replay")
    group.add_argument("--detail", dest="times", action="store_const",
                       const=DETAIL_TIMES, help="Extended original-clock replay through 6500 ms")
    group.add_argument("--motion", dest="times", action="store_const",
                       const=MOTION_TIMES, help="Inspect 750-1600 and 3200-4500 ms transitions")


def original_status(path):
    if not path.is_file():
        return "missing"
    try:
        with Image.open(path) as image:
            channels = image.convert("RGB").getextrema()
            return "blank" if all(low == high for low, high in channels) else "visible"
    except (OSError, ValueError):
        return "broken"


def read_rows(root):
    rows = {}
    path = root / "vk/capture.tsv"
    if path.exists():
        with path.open(encoding="utf-8-sig", errors="replace", newline="") as stream:
            for row in csv.DictReader(stream, delimiter="\t", quoting=csv.QUOTE_NONE):
                if row.get("stem") and row.get("status"):
                    rows.setdefault(row["stem"], {})[row["ms"]] = row
    return rows


def collect(inventory, root, times=TIMES):
    rows = read_rows(root)
    hef_rows = read_rows(root / "hef") if (root / "hef").is_dir() else rows
    entries = []
    for item in json.loads(inventory.read_text(encoding="utf-8-sig"))["effects"]:
        name, kind = item["id"], item["type"].lower()
        if not name or any(c in name for c in "/\\:") or name in (".", ".."):
            raise ValueError(f"Invalid effect id: {name!r}")
        entry = {
            "id": name,
            "kind": kind,
            "file": item["file"],
            "parts": item.get("element_counts", {}),
        }
        entries.append(entry)
        entry["fixture"] = item.get("fixture", "") if kind == "hef" else ""
        if kind == "hef" and not entry["fixture"]:
            continue
        if kind not in ("eft", "hef"):
            raise ValueError(f"Unknown effect type: {kind}")
        prefix = "hef/" if kind == "hef" and (root / "hef").is_dir() else ""
        entry["prefix"] = prefix
        source = root / prefix / "original" / name
        target = root / prefix / "vk" / name
        timing = source / "timing.json"
        try:
            actual = json.loads(timing.read_text(encoding="utf-8-sig"))
        except (OSError, ValueError):
            actual = {}
        shots = (hef_rows if prefix else rows).get(name, {})
        entry["error"] = shots.get("-", {}).get("error") or ""
        problems = []
        aligned = alignment(source, target, problems)
        entry["desync"] = problems[0] if problems else ""
        frames = entry["frames"] = []
        # A task that the original manager retired has no later clock to replay.
        # Keep every target through its last observed tick, including any gaps.
        retirement = source / "retired.txt"
        if retirement.exists() and (source / "replay.tsv").exists():
            last = int(retirement.read_text(encoding="ascii"))
            if last >= times[0]:
                entry["retired"] = last
        for ms in times:
            if ms > entry.get("retired", times[-1]):
                break
            t = str(ms)
            at = actual.get(t) if isinstance(actual, dict) else None
            if type(at) not in (float, int) or not math.isfinite(at) or at < 0:
                at = None
            left = original_status(source / (t + ".png"))
            row = shots.get(t, {})
            right = row.get("status", "unknown")
            image = target / (t + ".bmp")
            if not image.is_file():
                right = "missing"
            elif image.stat().st_size < 54:
                right = "broken"
            simulated, synced = aligned.get(ms, (ms, False))
            frames.append(
                {
                    "ms": ms,
                    "at": at,
                    "vk_ms": simulated,
                    "synced": synced and simulated == at,
                    "left": left,
                    "right": right,
                    "tri": row.get("triangles"),
                    "cameras": row.get("camera_objects"),
                }
            )
        entry["missing"] = any("missing" in (f["left"], f["right"]) for f in frames)
        entry["broken"] = bool(entry["error"]) or any(
            "broken" in (f["left"], f["right"]) for f in frames
        )
        entry["unknown"] = any(
            (f["at"] is None and f["left"] != "missing") or f["right"] == "unknown"
            for f in frames
        )
        entry["offset"] = any(
            f["at"] is not None and f["at"] != f["vk_ms"] for f in frames
        )
        entry["pairs"] = sum(f["left"] == f["right"] == "visible" for f in frames)
        for side in ("left", "right"):
            entry[side + "Missing"] = any(f[side] == "missing" for f in frames)
            entry[side + "Empty"] = any(
                f[side] in ("blank", "ended") for f in frames
            ) and not any(f[side] == "visible" for f in frames)
        entry["empty"] = entry["leftEmpty"] or entry["rightEmpty"]
        entry["unpaired"] = (
            not entry["pairs"]
            and any(f["left"] == "visible" for f in frames)
            and any(f["right"] == "visible" for f in frames)
        )
    return entries


PAGE = r"""<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>仙剑四 · 特效对照室</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#10161c;color:#e4ebe9;font:14px/1.5 system-ui,"Microsoft YaHei",sans-serif}
header,nav,.row,.bar,footer{display:flex;align-items:center;gap:9px;flex-wrap:wrap}
header{background:#182129;padding:13px 22px;border-bottom:1px solid #30404b}
b,h1,h2{margin:0;font-weight:600}h1{font-size:19px;letter-spacing:2px}h2{font:600 21px monospace}
small,.note{color:#9fb2bd;font-size:12px}strong{color:#79d7c8}.space{flex:1}
input,textarea,select,button,.btn{background:#1e2a34;border:1px solid #374b59;border-radius:7px;color:inherit;font:inherit;padding:7px 11px}
button,.btn,select{cursor:pointer}button:hover,.btn:hover{background:#304550}button.on,button.primary{border-color:#77cebe;color:#9fede0;background:#193f3c}
button:disabled{opacity:.35;cursor:default}aside{padding:16px;width:250px;border-right:1px solid #30404b;display:flex;gap:9px;flex-direction:column}
aside input,aside select{width:100%}aside nav button{flex:1}main{display:flex;height:calc(100vh - 68px);min-height:470px}
#catalog{overflow:auto;flex:1}#catalog button{display:flex;align-items:center;justify-content:space-between;width:100%;border-color:transparent;margin:2px 0;font-family:monospace}
#catalog button.on{border-color:#77cebe}#catalog small{white-space:nowrap;font-size:11px}article{flex:1;min-width:0;padding:18px 22px;overflow:auto}
.bar{margin:14px 0}.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}figure{margin:0;min-width:0;background:#1e2a34;border-radius:10px;overflow:hidden}
figcaption{padding:10px;color:#bcd1dd;display:flex;justify-content:space-between;gap:5px;flex-wrap:wrap}
.shot{background:#050709;aspect-ratio:4/3;display:grid;place-items:center;position:relative;color:#c5a976}
.shot img{width:100%;height:100%;object-fit:contain;position:absolute}#pair{max-width:1612px}
.warn,#problem{color:#f6bf78}#timeline{display:flex;gap:5px;flex-wrap:wrap}#timeline button{font-size:13px}
#details{margin:10px 0;overflow-wrap:anywhere}footer{border-top:1px solid #30404b;padding-top:14px;margin-top:15px}
textarea{flex:1;min-width:200px;resize:vertical}#meta{margin:6px 0;overflow-wrap:anywhere}
#review{max-width:1612px}#problem{white-space:pre-wrap;overflow-wrap:anywhere}.muted{opacity:.6}
@media(max-width:930px){aside{width:179px;padding:7px}article{padding:10px}.grid{gap:5px}header{padding:8px}figcaption{font-size:12px}}
@media(max-width:650px){main{display:block;height:auto}aside{height:220px;width:100%}#catalog button{width:auto;display:inline-flex;gap:8px}main article{overflow:visible}}
</style>
<header><h1>仙剑四 · 特效对照室</h1>__OVERVIEW__<span id="counts"></span><div class="space"></div>
<small id="saved"></small><button id="export">导出复核记录</button><label class="btn">导入记录<input id="import" hidden type="file" accept=".json"></label></header>
<main><aside><nav><button id="eft"></button><button id="hef"></button></nav>
<input id="search" placeholder="检索编号或对象类型" aria-label="搜索">
<select id="filter" aria-label="筛选"><option value="">全部特效</option><option value="未复核">未复核</option><option>通过</option><option>有差异</option><option>待补拍</option><option>未复现</option><option value="missing">缺少截图</option><option value="leftMissing">原版缺图</option><option value="rightMissing">VK 缺图</option><option value="empty">无有效画面</option><option value="leftEmpty">原版无有效画面</option><option value="rightEmpty">VK 无有效画面</option><option value="unpaired">有效画面未对齐</option><option value="offset">采样有偏差</option><option value="unknown">计时或记录缺失</option><option value="broken">读取或渲染异常</option></select>
<small id="results"></small><div id="catalog"></div></aside>
<article><div class="row"><h2 id="name"></h2><span id="meta" class="note"></span><div class="space"></div><button id="prev">↑ 上一项</button><button id="next">下一项 ↓</button></div>
<div id="details" class="note"></div><div id="review">
<a id="sheet" style="color:#9bdfff" target="_blank" rel="noopener" hidden>查看全部对照长图</a>
<span id="metric" class="note"></span>
<div class="bar"><button id="play" class="primary">▶ 同步连播</button><div id="timeline"></div><small>毫秒 · ← → 切帧</small></div>
<div class="grid" id="pair"></div><div id="problem"></div>
<footer><b>人工复核</b><select id="status" aria-label="人工复核状态"><option>未复核</option><option>通过</option><option>有差异</option><option>待补拍</option><option>未复现</option></select>
<textarea id="memo" rows="2" placeholder="记录颜色、亮度、形态、挂点或镜头差异…" aria-label="备注"></textarea></footer>
<p class="note">按钮为目标时间，图注为实测时间，Δ = 原版 − VK。连播按采样序列展示，不代表实际速度。纯色、结束或未配对不等于渲染错误；没有自动通过。记录保存在当前浏览器，请定期导出。</p>
</div></article></main>
<script>
const items=__ITEMS__, $=id=>document.getElementById(id), entries=items.filter(e=>e.frames), key='pal4-fx-review-v1:'+location.pathname;
const reviewKey=e=>e.kind==='eft'?e.id:'hef:'+e.id;
const labels={blank:'纯色 / 无有效画面',visible:'有画面',ended:'已结束',missing:'缺图',unknown:'缺记录',broken:'无法读取'};
const states=Array.from($('status').options,o=>o.value);
let kind='eft',list=[],selected,index=0,playing=false,timer,serial=0,notes=Object.create(null);
function load(obj){
 for(const e of entries){
  const r=obj?.[reviewKey(e)];if(r&&states.includes(r.status)&&typeof r.memo==='string')notes[reviewKey(e)]={status:r.status,memo:r.memo};
 }
}
try{load(JSON.parse(localStorage.getItem(key)))}catch{}
const status=e=>notes[reviewKey(e)]?.status||'未复核';
function persist(){
 try{localStorage.setItem(key,JSON.stringify(notes));$('saved').textContent='已保存到本机'}
 catch{$('saved').textContent='浏览器存储不可用，请导出'}
}
function summary(){
 $('counts').textContent='可复核 EFT / HEF '+entries.filter(e=>status(e)!=='未复核').length+' / '+entries.length;
}
function save(){
 if(!selected?.frames)return;
 notes[reviewKey(selected)]={status:$('status').value,memo:$('memo').value};
 persist();summary();
}
function stop(){
 playing=false;clearTimeout(timer);$('play').textContent='▶ 同步连播';
}
function tag(e){return !e.frames?'清单':status(e)!=='未复核'?status(e):e.broken?'异常':e.missing?'缺图':e.empty?'无画面':e.offset?'偏差':e.metric?.scene?e.metric.gate:'未复核'}
function rebuild(prefer=selected){
 stop();const query=$('search').value.trim().toLowerCase(),filter=$('filter').value;
 list=items.filter(e=>e.kind===kind&&(e.file+' '+(e.fixture||'')+' '+Object.keys(e.parts).join(' ')).toLowerCase().includes(query)&&
 (!filter||(e.frames&&(status(e)===filter||e[filter]===true))));
 $('results').textContent='匹配 '+list.length+' 项';
 $('catalog').replaceChildren(...list.map(e=>{
  const b=document.createElement('button'),s=document.createElement('small');
  b.textContent=e.id;s.textContent=tag(e);b.append(s);b.onclick=()=>choose(e);return b;
 }));
 choose(list.includes(prefer)?prefer:list[0]);
}
function choose(e){
 stop();serial++;selected=e;
 const pos=list.indexOf(e);
 [...$('catalog').children].forEach((b,i)=>b.classList.toggle('on',i===pos));
 $('catalog').children[pos]?.scrollIntoView({block:'nearest'});
 $('prev').disabled=pos<1;$('next').disabled=pos<0||pos===list.length-1;
 $('name').textContent=e?.file||'无匹配项目';$('meta').textContent='';
 $('details').textContent=e?[e.fixture||'',...Object.entries(e.parts).map(([k,v])=>k+' × '+v)].filter(Boolean).join(' · '):'';
 $('review').hidden=!e?.frames;
 if(!e)return;
 if(!e.frames){$('meta').textContent='HEF 仅列清单，未指定治具';return}
 $('meta').textContent='有效画面对 '+e.pairs+'/'+e.frames.length+(e.leftMissing?' · 原版缺图':'')+(e.rightMissing?' · VK 缺图':'')+(e.leftEmpty?' · 原版无画面':'')+(e.rightEmpty?' · VK 无画面':'')+(e.unpaired?' · 有效画面未对齐':'')+(e.offset?' · 采样有偏差':'')+(e.unknown?' · 记录不全':'');
 if(e.retired)$('meta').textContent+=' · 原版任务结束，最后记录 '+e.retired+' ms';
 $('problem').textContent=e.error;
 $('sheet').hidden=!e.sheet;
 $('sheet').href='sheets/'+(e.prefix||'')+encodeURIComponent(e.id)+'.png';
 const m=e.metric;
 $('metric').textContent=m?'　'+m.category+(m.gate?' · '+m.gate:'')+(m.min_rgb==null?'':' · 最低相似度 '+(100*m.min_rgb).toFixed(2)+'%')+(m.rgb_delta==null?'':' · RGB 差异 '+(100*m.rgb_delta).toFixed(1)+'%')+(m.vk_rgb_ratio==null?'':' · VK / 原版 RGB 总量 '+m.vk_rgb_ratio+'×')+'（仅供筛查）':'';
 if(m?.scene){
  $('metric').textContent=m.scene+' · '+m.gate+' · '+m.scene_note;
  index=Math.max(0,e.frames.findIndex(f=>f.at===m.worst_ms));
 }
 $('status').value=status(e);$('memo').value=notes[reviewKey(e)]?.memo||'';
 render(Math.min(index,e.frames.length-1));
}
async function panel(e,f,original){
 const fig=document.createElement('figure'),caption=document.createElement('figcaption'),title=document.createElement('b'),info=document.createElement('span'),box=document.createElement('div');
 let state=original?f.left:f.right;
 title.textContent=original?'原版 PAL4.exe':'VK 重写版';box.className='shot';
 caption.append(title,info);fig.append(caption,box);
 if(state!=='missing'&&state!=='broken'){
  const img=new Image();img.src=(e.prefix||'')+(original?'original/':'vk/')+encodeURIComponent(e.id)+'/'+f.ms+(original?'.png':'.bmp');
  try{await img.decode();box.append(img)}catch{state='broken'}
 }
 if(!box.firstChild)box.textContent=labels[state];
 const timing=original?f.at===null?'实测未知':f.at+' ms · Δ '+(f.at>f.vk_ms?'+':'')+Number((f.at-f.vk_ms).toFixed(3))+' ms':f.vk_ms+' ms'+(f.tri?' · '+f.tri+' 三角':'');
 info.textContent=timing+' · '+(labels[state]||state);
 if(state!=='visible'||original&&f.at!==f.vk_ms)info.className='warn';
 return fig;
}
async function render(i){
 clearTimeout(timer);
 const token=++serial,e=selected,f=e.frames[i];index=i;
 $('timeline').replaceChildren(...e.frames.map((shot,j)=>{
   const b=document.createElement('button');b.textContent=e.metric?.scene?(shot.at??shot.ms):shot.ms;b.className=j===i?'on':'';
   if(e.metric?.scene && shot.at===e.metric.worst_ms){b.title='最低相似度帧';b.textContent+=' *'}
   b.onclick=()=>{stop();render(j)};return b;
 }));
 $('pair').textContent='正在加载同一时间点的两张截图…';
 const pair=await Promise.all([panel(e,f,true),panel(e,f,false)]);
 if(token!==serial)return;
 $('pair').replaceChildren(...pair);
 const score=e.metric?.scores?.[i];
 $('problem').textContent=e.error||(score==null?'无有效 RGB 对照':(f.synced?'同帧 · 双随机流一致':'参考分 · 未确认同步')+'　RGB 相似度 '+(100*score).toFixed(2)+'%　'+(score>=0.90?'达到 90%':'低于 90%'));
 if(e.metric?.signal_scores?.[i]!=null)$('problem').textContent+=' · 特效净变化 '+(100*e.metric.signal_scores[i]).toFixed(2)+'%';
 if(playing)timer=setTimeout(()=>render((i+1)%e.frames.length),700);
}
function tab(k){
 kind=k;$('filter').value='';$('filter').hidden=!entries.some(e=>e.kind===k);
 for(const v of ['eft','hef']){
  $(v).textContent=v.toUpperCase()+' '+items.filter(e=>e.kind===v).length;
  $(v).classList.toggle('on',k===v);
  $(v).onclick=()=>tab(v);
 }
 rebuild();
}
$('play').onclick=()=>{if(playing)return stop();playing=true;$('play').textContent='Ⅱ 暂停';render(index)};
$('prev').onclick=()=>choose(list[list.indexOf(selected)-1]);$('next').onclick=()=>choose(list[list.indexOf(selected)+1]);
$('search').oninput=$('filter').onchange=()=>rebuild();
$('memo').oninput=save;$('status').onchange=()=>{save();rebuild()};
document.onkeydown=ev=>{
 if(ev.target.matches('textarea,input,select')||!selected)return;
 if(ev.key==='ArrowDown')$('next').click();else if(ev.key==='ArrowUp')$('prev').click();
 else if(selected.frames&&['ArrowLeft','ArrowRight'].includes(ev.key)){stop();const n=selected.frames.length;render((index+n+(ev.key==='ArrowLeft'?-1:1))%n)}
 else return;ev.preventDefault();
};
$('export').onclick=()=>{
 const data={schema:'pal4-effect-review-v1',reviews:Object.fromEntries(entries.map(e=>[reviewKey(e),{status:status(e),memo:notes[reviewKey(e)]?.memo||'',frames:e.frames,error:e.error}]))};
 const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([JSON.stringify(data,null,2)],{type:'application/json'}));a.download='PAL4-FX-review.json';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
};
$('import').onchange=async ev=>{
 try{const data=JSON.parse(await ev.target.files[0].text());if(data.schema!=='pal4-effect-review-v1'||!data.reviews)throw Error();
 if(confirm('将用导入记录覆盖相同编号的本机复核，继续吗？')){load(data.reviews);persist();summary();rebuild()}}
 catch{alert('不是有效的 PAL4 特效复核记录')}finally{ev.target.value=''}
};
for(const [value,title] of [['dim','VK 总量不足一半'],['bright','VK 总量超过两倍'],['onlyLeft','仅原版有画面'],['onlyRight','仅 VK 有画面']]){
 if(entries.some(e=>e[value]))$('filter').add(new Option(title,value));
}
summary();
const initial=entries.find(e=>encodeURIComponent(e.id)===location.hash.slice(1))||entries.find(e=>e.id==='H_065'&&e.pairs);
tab(initial?.kind|| (items.some(e=>e.kind==='eft')?'eft':'hef'));
if(initial){index=0;choose(initial)}
</script></html>"""


def generate(inventory, root, metrics=None, times=TIMES):
    entries = collect(inventory, root, times)
    for entry in entries:
        entry["sheet"] = (root / "sheets" / entry.get("prefix", "") / (entry["id"] + ".png")).is_file()
        metric_key = (entry["kind"], entry["id"])
        if entry.get("frames") and metrics and (metric_key in metrics or entry["id"] in metrics):
            row = metrics.get(metric_key, metrics.get(entry["id"]))
            entry["metric"] = row
            ratio = row["vk_rgb_ratio"]
            if row["samples"] == len(entry["frames"]) and ratio is not None and entry["pairs"]:
                entry["dim"] = ratio < 0.5
                entry["bright"] = ratio > 2
            entry["onlyLeft"] = row["category"] == "仅原版有画面"
            entry["onlyRight"] = row["category"] == "仅 VK 有画面"
    root.mkdir(parents=True, exist_ok=True)
    page = PAGE.replace(
        "__ITEMS__",
        json.dumps(entries, ensure_ascii=False, separators=(",", ":")).replace(
            "<", "\\u003c"
        ),
    )
    page = page.replace(
        "__OVERVIEW__",
        '<a style="color:#9bdfff" href="overview.html">全图速览</a>' if metrics else "",
        1,
    )
    (root / "index.html").write_text(page, encoding="utf-8")
    print(
        root / "index.html",
        "EFT:",
        sum(e["kind"] == "eft" for e in entries),
        "HEF:",
        sum(e["kind"] == "hef" for e in entries),
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inventory", type=Path, required=True)
    parser.add_argument("--root", type=Path, required=True)
    add_sampling_option(parser)
    args = parser.parse_args()
    generate(args.inventory, args.root, times=args.times)
