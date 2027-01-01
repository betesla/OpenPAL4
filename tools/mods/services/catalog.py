"""Build independent, signed service configurations using only the author CLI."""
import argparse
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
TOOLS=HERE.parent
sys.path.insert(0,str(TOOLS/"story"))
from prepare import materialize


def create(a):
    party=["demo.formation","demo.presentation","demo.costume"]
    def profile(packages,**options):
        return dict(base="pal4.base",enabled=packages,**options)
    choices={"presentation/services":"demo.presentation","combat/formation":"demo.formation"}
    plans={"classic": profile([]), "four":profile(party,resources=choices),
           "chain":profile([*party,"demo.tactics","demo.link"],providers={"combat.physical":"demo.tactics"},resources=choices),
           "replace":profile(["demo.market","demo.direction"]),
           "parallel":profile(["demo.parallel"],capabilities=["network.session"])}
    projects=[TOOLS/"combat/pal4.base",TOOLS/"actors/demo.costume",
              *[HERE/("demo."+name) for name in ["formation","presentation","tactics","link"]]]
    projects.extend([TOOLS/"story/demo.market",TOOLS/"story/demo.direction"])
    projects.append(TOOLS/"network/example")
    if a.render:
        shaders=["demo.detail","demo.wet","demo.grade","demo.lighting"]
        projects.extend(TOOLS/"render"/id for id in shaders)
        plans["shaders"]=profile(shaders)
        projects.append(TOOLS/"render/demo.rune")
        plans["rune"]=profile([*shaders,"demo.rune"])
        projects.append(TOOLS/"render/demo.dusk")
        plans["dusk"]=profile(["demo.dusk"],resources={"shader/forward":"demo.dusk"})
    materialize(a,projects,plans)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ("host","key","clang","output"):
        parser.add_argument("--"+key,type=Path,required=True)
    parser.add_argument("--render",action="store_true")
    create(parser.parse_args())
