"""Render the author-by-author work queue from the signed inputs, not file counts."""
import argparse
from pathlib import Path
from assemble import HERE, check, read, sha


def rows(dist):
    snapshot=read(HERE/"sources.json")
    inputs=snapshot["entries"]
    editions={row["id"]:row for name in ("sources","extra_sources")
              for row in read(HERE/"gameplays"/(name+".json"))["entries"]}
    check(set(editions)==set(snapshot["gameplays"]),"gameplay catalog drift")
    check(not set(editions).intersection(inputs),"ambiguous registry id")
    previous={r["source"]:r for r in read(HERE/"legacy_ports/mapping.json")["works"]}
    packages=read(dist/"index.json")["entries"]
    check(packages.keys()<=(inputs|editions).keys(),"package outside catalog")
    for name,source in sorted((inputs|editions).items()):
        if name in packages:
            spec=packages[name]
            check(sha(dist/"packages"/(name+".p4mod"))==spec["digest"],"package changed: "+name)
            for field in ("author","version","sha256"):
                check(source[field]==spec["origin"][field],"origin drift: "+name+"."+field)
            level="已有工程与签名包"
        elif name in previous:
            level="历史 VK 版待对齐"
        elif source.get("unverified"):
            level="来源待补验"
        elif name=="aither.flicker_fix":
            level="原版 VK 已防重复提交，需实测对照"
        elif name in ("daoanlan.900pvideos","daoanlan.mp4pilot"):
            level="已核发布清单，缺本地授权原片"
        elif name=="pal4plus.steamvr":
            level="专用硬件"
        else:
            level={"music-excluded":"仅有目录，需本地授权素材","archive":"混合内容待迁移",
                   "inherits":"依赖母版待迁移","native":"原生逻辑待重写"}.get(source.get("kind"),"待迁移")
        yield ("玩法" if name in editions else "普通",name,source["name"],source["version"],source["author"],level)


def render(dist):
    items=list(rows(dist))
    lines=["# VK 作品迁移台账","","由 `coverage.py` 从登记快照、来源清单和本地签名包重新生成。"
           "每个 ID 只计一次，版本分包按目录保留。署名按目录原文，另保留原签名清单署名。"
           "“已有工程与签名包”只说明有可安装产物，不表示功能相同或双端验收通过。"
           "验证证据和缺口见 [迁移说明](README.md)。",""]
    for category in ("普通","玩法"):
        group=[r for r in items if r[0]==category]
        built=sum(r[-1]=="已有工程与签名包" for r in group)
        lines.extend([f"## {category}：已签包 {built} / {len(group)}","",
                      "| ID | 作品 | 来源版本 | 作者 | 状态 |","| --- | --- | --- | --- | --- |"])
        for _,name,title,version,author,status in group:
            cells=[str(s).replace("|","&#124;").replace("\n"," ") for s in (name,title,version,author,status)]
            lines.append("| "+" | ".join(cells)+" |")
        lines.append("")
    return "\n".join(lines)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("dist",type=Path)
    p.add_argument("--check",action="store_true")
    a=p.parse_args()
    text=render(a.dist)
    target=HERE/"COVERAGE.md"
    if a.check:check(text==target.read_text(encoding="utf8"),"work queue out of date")
    else:target.write_text(text,encoding="utf8")
    print(*[s for s in text.splitlines() if s.startswith("## ")],sep="\n")
