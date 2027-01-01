"""Publish and restore a real M10 chapter checkpoint from an unmodified private slot."""
import argparse
import importlib.util
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import shutil
import sys
from threading import Event

tools = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(tools.parents[1]/"game/tests/mods"))
spec=importlib.util.spec_from_file_location("wine_route",tools/"ports/p5/trial/verify.py")
wine=importlib.util.module_from_spec(spec)
spec.loader.exec_module(wine)
from layer_receipts import audit


def check_run(a, name, src, stop, anchor=None):
    a.output = a.out/name
    a.output.mkdir()
    game = a.output/"game"
    env = dict(PAL4_PC_LIVE_WAYPOINTS="1")
    if anchor:
        env["PAL4_TEST_STORY_ANCHOR"] = str(anchor)
    done = Event()
    with ThreadPoolExecutor(max_workers=1) as pool:
        press = pool.submit(wine.press_wine_space, a, game, done)
        try:
            wine.launch(a.exe,a.data,src,a.profile,game,stop,timeout=a.timeout,
                        env_extra=env,route=wine.wine_route(a))
        finally:
            done.set()
            press.result()
    log = (game/"logs/runtime.log").read_text("utf8",errors="replace")
    wine.check(log.count(stop)==1 and "story node rejected" not in log and
               "story node operation failed" not in log and "fatal=" not in log,"failed "+name)
    wine.check(wine.sha(src)==wine.sha(game/"private/save/0.dat"),"changed private slot")
    return log


def main(a):
    wine.check(wine.sha(a.slot)==wine.WINE and not a.out.is_relative_to(wine.REPO),"use private 99 wine inputs")
    a.out.mkdir(parents=True)
    root = a.out/"anchor"
    (root/"save").mkdir(parents=True)
    shutil.copyfile(a.slot,root/"save/0.dat")
    a.at, a.partial, a.early, a.expire = [-85,-3,-70],False,False,False
    first = check_run(a,"before",a.slot,"story checkpoint published=21",root)
    checkpoint = root/"save/21.dat"
    report = audit(checkpoint.read_bytes())
    wine.check(report["baseSha256"]==wine.WINE and "story checkpoint=threshold" in first,
               "cold base polluted or wrong threshold")
    original = wine.sha(checkpoint)
    restored = check_run(a,"after",checkpoint,"content room shot=001")
    wine.check(restored.count("story restore=threshold")==1 and wine.sha(checkpoint)==original,
               "incorrect restore or duplicate")
    wine.check(wine.sha(a.slot)==wine.WINE,"modified source")
    (a.out/"receipt.json").write_text(json.dumps(report,indent=2))
    print("PASS M10 threshold: private DAT published, cold base identical, restored once into room")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("out","profile","slot","exe","data"):
        p.add_argument("--"+k,type=lambda v:Path(v).resolve(),required=True)
    p.add_argument("--timeout",type=int,default=240)
    p.add_argument("--audio",default="null")
    main(p.parse_args())
