"""A local-only, side-by-side inspection sheet. Keeps captures, logs and assets out of Git."""
from argparse import ArgumentParser
import html
import json
from pathlib import Path
import shutil
from urllib.parse import quote


def build(config):
    root=config.parent
    evidence=json.loads(config.read_bytes())
    escape=html.escape
    def file(raw):
        original=Path(raw)
        if not original.is_absolute() or not original.is_file():
            raise ValueError(raw)
        return original
    def link(raw):
        target=file(raw)
        return target.as_uri()
    def read(name):
        return json.loads(file(evidence[name]).read_bytes())
    def photo(name, raw):
        source=file(raw)
        if source.suffix.lower() not in (".png",".bmp"):
            raise ValueError("expected a real frame capture")
        dest=root/"frames"/(name+source.suffix.lower())
        dest.parent.mkdir(exist_ok=True)
        shutil.copyfile(source,dest)
        return quote(dest.relative_to(root).as_posix())
    m=read("mcp")
    before=m["original"]
    after=m["updated"]
    trace=m["diff"]
    if (before["pid"]!=after["pid"] or not trace["sameInputs"] or not trace["sameRandom"]
            or before["generation"]>=after["generation"]):
        raise ValueError("not a matching MCP replay")
    hp=trace["settlement"]["hp_after"]
    table=read("render")
    variants=[]
    for key in ("classic","shaders","rune","rune-low","dusk"):
        early=table[key]["cold"]
        later=table[key]["reopen"]
        if not early["verified"] or early["images"]!=later["images"]:
            raise ValueError("missing device recreation")
        gpu=early["frames"].get("composed", early["frames"]["baseline"])["gpuMs"]
        variants.append(f'<tr><td>{key}</td><td>{len(early["order"])}</td><td>{early["coldMs"]:.1f} ms</td>'
                        f'<td>{early["warmMs"]:.1f} ms</td><td>{gpu:.2f} ms</td>'
                        f'<td>{early["peakWorkingSetBytes"]/1048576:.0f} MiB</td></tr>')
    def pair(title, caption, left, right, item):
        a=photo(item+"-a",left)
        b=photo(item+"-b",right)
        return f"""<section><h2>{escape(title)}</h2><p>{escape(caption)}</p><div class="pair">
        <a href="{a}"><img alt="左图" src="{a}"></a>
        <a href="{b}"><img alt="右图" src="{b}"></a></div></section>"""
    def folder(name):
        return Path(evidence[name])
    scene=Path(evidence["render"]).parent
    actors=folder("costume")
    net=read("net")
    net_path=Path(evidence["net"]).parent/"player-001"
    content=pair("01　同一场战斗，换掉伤害公式",
                 f"左 20% · 右 50% ｜ 目标结算后 {hp['before']} → {hp['after']} HP。进程 {before['pid']}，同输入、同随机流，代 {before['generation']} → {after['generation']}。",
                 before["screenshot"]["path"],after["screenshot"]["path"],"mcp")
    content+=pair("02　同一角色，单独启用换装","仅切换 demo.costume。左侧基础包，右侧换装；另有卸载后逐像素恢复的第三轮。",
                  actors/"classic/initial.png",actors/"costume/initial.png","costume")
    content+=pair("03　四人队伍与连携服务","左侧沿用官方物理规则，右侧由 demo.tactics 调用独立的 demo.link。注意战斗左侧的第四人状态与敌方血量。",
                  evidence["four"],evidence["chain"],"party")
    content+=pair("04　青鸾峰：替换整套前向程序","左侧签名默认管线与原图逐像素一致；右侧改用第三方的 demo.dusk。",
                  scene/"classic/cold/baseline.bmp",scene/"dusk/cold/baseline.bmp","forward")
    content+=pair("05　保住门上的提示","左侧 6 个模块，右侧限制为 fragment 后保留 3 个模块。降级在同一台 PC 模拟，没有冒充低配设备实测。",
                  scene/"rune/cold/composed.bmp",scene/"rune-low/cold/composed.bmp","clue")
    content+=pair("06　同图与异图","同机两端、私有 TLS 会话。切图后远端标记隐藏，聊天可保留；不是跨网实测。",
                  net_path/net["same"],net_path/net["different"],"ghost")
    content+=pair("07　没有仙四基础包的世界","灯屿：战斗中存档，新进程恢复后获胜并到达渡口。只加载灯屿及其日志扩展。",
                  evidence["isleFight"],evidence["isleEnd"],"isle")
    if "offer" in evidence:
        bag=read("offer")
        if ([i["visible"] for i in bag["funded"]] != [1000,800,800] or
                [i["visible"] for i in bag["poor"]] != [60,60,60] or
                any(i["base"]!=1000 for i in bag["funded"])):
            raise ValueError("invalid offer receipt")
        content+=pair("08　神剑只扣扩展层的 200 文",
                      "探索时按 Ctrl+B 查看，5 秒内再按确认。基础余额始终是 1000 文；第三次不会重扣。余额 60 文时不会成交。",
                      bag["funded"][0]["capture"],bag["funded"][1]["capture"],"offer")
    if "route" in evidence:
        route=read("route")
        loads=read("return")
        if not route or not loads["loads"] or route[-1]["output"]!=loads["slots"][-1]["hash"]:
            raise ValueError("route and cold-start receipts do not match")
        rows=[]
        for stage in route:
            if stage["layers"]!=loads["layers"]:
                raise ValueError("suspended layer mismatch")
            rows.append(f'<tr><td>{escape(stage["stage"])}</td><td>{int(stage["story"])}</td>'
                        f'<td>{len(stage["assertions"])}</td><td>{"有" if stage["hpLock"] else "无"}</td>'
                        f'<td>{stage["seconds"]:.1f} s</td></tr>')
        content+=f"""<section><h2>09　换机后再回到 PC</h2>
        <p>Android 命令行续存 → Windows VK 以缺包配置分段推进 → 启动器导回 → 关闭、启用、再次启用。
        各段均保留未知扩展层。分段使用定位，太平村普通攻击团灭后以保血模式验证交接，不算普通难度通关。</p>
        <article><table><tr><th>路线</th><th>主线</th><th>断言</th><th>保血</th><th>进程时长</th></tr>
        {''.join(rows)}</table></article><p>回读：{escape(loads["loads"][-1]["base"])}<br>
        {escape(loads["loads"][-1]["gift"])}</p></section>"""
    links="　".join(f'<a href="{link(value)}">{escape(label)}</a>' for label,value in evidence["links"].items())
    page=f"""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
    <meta name="viewport" content="width=device-width,initial-scale=1"><title>VK MOD · 本机验收</title>
    <style>*{{box-sizing:border-box}}body{{background:#0c1920;color:#f2ecdc;margin:auto;max-width:1280px;padding:4vw;font:16px/1.7 "Microsoft YaHei",sans-serif}}
    h1{{font:600 clamp(28px,4vw,54px)/1.2 serif;margin:12px 0 24px}}h2{{margin:0;font-size:23px}}
    p{{color:#b8cdd0}}small,a{{color:#8ad5bc}}small{{letter-spacing:.15em}}section{{border-top:1px solid #34505a;margin-top:42px;padding-top:22px}}
    .pair{{display:grid;grid-template-columns:1fr 1fr;gap:12px}}img{{width:100%;height:auto;display:block;background:#091418;border-radius:4px}}
    th,td{{padding:10px;text-align:left;border-bottom:1px solid #34505a}}table{{width:100%;white-space:nowrap}}article{{overflow:auto}}
    @media(max-width:760px){{.pair{{grid-template-columns:1fr}}}}</style>
    <small>OPENPAL4　/　VK　/　S3–S8　·　未发布</small><h1>用真实画面对照 MOD 的效果</h1>
    <p>点击截图看原尺寸。项目目录中的编号启动脚本用于试玩，各自使用独立存档。以下是指定场景的回执，不代表全平台或全剧情通过。</p>
    {links}{content}<section><h2>青鸾峰 · Windows VK</h2><p>同一 800×600 机位，单帧 GPU 时间和进程峰值工作集。非帧率承诺。每组另有新进程复核。</p>
    <article><table><tr><th>配置</th><th>局部模块</th><th>冷编译</th><th>暖编译</th><th>GPU</th><th>峰值内存</th></tr>
    {''.join(variants)}</table></article></section></html>"""
    (root/"index.html").write_text(page,encoding="utf-8")


if __name__=="__main__":
    parser=ArgumentParser(description=__doc__)
    parser.add_argument("evidence",type=Path)
    build(parser.parse_args().evidence.resolve(strict=True))
