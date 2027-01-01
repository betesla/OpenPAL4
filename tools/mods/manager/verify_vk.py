"""Start the exact active private branch via the GUI handoff; hidden Windows VK only."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE),str(HERE.parent/"combat"),str(HERE.parent)]
from live import displays
from handoff import verified_game, local_entry_config
from manager import Manager
from engines import EngineStore


def run(executable, output, slot, actor=None):
    paths = local_entry_config(executable.with_name("manager-launch.json"))
    manager = Manager(paths["managerRoot"], paths["host"])
    store = EngineStore(paths["engineRoot"])
    output.mkdir(parents=True,exist_ok=False)
    state = store._state()["healthy"][0]
    branch, _ = store._branch(state)
    source = branch/"user"/"save"/(str(slot)+".dat")
    digest = sha256(source.read_bytes()).hexdigest()
    proof = {}
    def hidden(argv, **options):
        if "--play" not in argv or "--data" not in argv or Path(options["cwd"]) != branch:
            raise RuntimeError("wrong managed command")
        if options["env"].get("PAL4_MANAGER_EXE") != str(executable):
            raise RuntimeError("settings route not configured")
        proof["monitors"] = displays()
        options["env"].update(PAL4_TEST_DISPLAY="1", __COMPAT_LAYER="HIGHDPIAWARE")
        if actor:
            options["env"]["PAL4_MOD_LOG"]=str(output/"assets.jsonl")
        old = branch/"logs"/"runtime.log"
        if old.exists():
            raise RuntimeError("use a fresh QA branch to avoid overwriting player logs")
        with (output/"player.log").open("wb") as log:
            options.update(stdout=log,stderr=subprocess.STDOUT)
            completed = subprocess.run([*argv,"--hidden","--load-slot",str(slot),"--test-seconds","20",
                                        "--audio-backend","null","--width","800","--height","600"],
                                       timeout=180, **options)
        rows = old.read_text(encoding="utf-8",errors="replace").splitlines()
        proof["display"] = next(row for row in rows if row.startswith("test_display "))
        proof["chapter"] = [r for r in rows if r.startswith(("layer ","SAVE_LAYER_"))]
        if actor:
            prefix="actors/palactor/"+actor+"/"
            events=[json.loads(row) for row in (output/"assets.jsonl").read_bytes().splitlines()]
            sources={e["key"]:e["source"] for e in events if e["event"]=="actor.asset"
                     and e["lock"]==state["lock"] and e["key"].startswith(prefix)}
            if not all(prefix+name in sources for name in (actor+".dff",actor+"_shadow.dff","c01.anm")):
                raise RuntimeError("managed player did not load the signed actor")
            proof["actorAssets"]=sources
        if ("desktop=3840x2160" not in proof["display"] or "saved_display_restore=skipped" not in proof["display"]
                or not any(row.startswith("layer base story=") for row in rows)
                or not any(row.startswith("story rules installed") for row in rows)):
            raise RuntimeError("chapter was not entered or monitor policy was not applied")
        return completed
    handoff = verified_game(manager,store,run=hidden,manager_exe=executable,data=paths["data"])
    if digest != sha256(source.read_bytes()).hexdigest():
        raise RuntimeError("source save changed")
    proof.update(source=digest, handoff=handoff, lock=state["lock"])
    (output/"evidence.json").write_text(json.dumps(proof,indent=2,ensure_ascii=False),encoding="utf-8")
    print("Verified managed private launch",state["slot"],proof["chapter"][0])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manager",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--slot",type=int,required=True)
    parser.add_argument("--actor", help="Require a signed actor in the real launched chapter")
    args=parser.parse_args()
    run(args.manager.resolve(strict=True),args.output.resolve(),args.slot,args.actor)
