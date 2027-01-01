"""Player-authorized private TLS loopback only, not evidence of separate Internet routes."""
import argparse
import json
import secrets
from pathlib import Path
import sys
import subprocess
import time

HERE=Path(__file__).resolve().parent
REPO=HERE.parents[2]
sys.path[:0]=[str(REPO),str(HERE.parent/"dev")]
from player import Player
from tools.mods.network.__main__ import Bridge
from tools.mods.network.relay import atomic


def wait(path, valid=lambda value:True,timeout=8):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        try:
            value=json.loads(path.read_bytes())
            if valid(value):
                return value
        except (OSError,ValueError):
            pass
        time.sleep(.03)
    raise TimeoutError(path)


def verify(a):
    folder=a.output.resolve()
    private=folder/"relay"
    private.mkdir(parents=True,exist_ok=False)
    candidate=json.loads((a.profile/"plan.json").read_bytes())
    assert "network.session" in candidate["lock"]["capabilities"]
    config=private/"relay-config.json"
    nonce=secrets.token_hex(24)
    atomic(config,dict(nonce=nonce,start=dict(op="host",capacity=2,name="青鸾")))
    player=Player(folder,a.exe,a.data,a.slot,ghost=private)
    guest=Bridge(True)
    state=private/"vk-state.json"
    frame=private/"vk-frame.json"
    relay=None
    def capture(minimum,maximum,frames):
        # A network message alone does not prove that the UI drew it.
        draws=private/"draw.jsonl"
        for _ in range(4):
            before=draws.stat().st_size if draws.exists() else 0
            result=player.send("resume",frames=frames)
            rows=draws.read_bytes()[before:].splitlines() if draws.exists() else []
            if rows:
                count=json.loads(rows[-1])["count"]
                if minimum<=count<=maximum:
                    result["submissions"]=count
                    return result
        raise RuntimeError(f"missing overlay evidence: expected {minimum}..{maximum}")
    try:
        player.start(dict(root=str(a.profile),digest=candidate["lockSha256"]))
        for _ in range(4):
            player.send("resume",frames=3)
            if state.exists() and wait(state)["view"]["phase"]=="world":break
        local=wait(state,lambda s:s["view"]["phase"]=="world")["view"]
        relay=subprocess.Popen([sys.executable,"-B","-m","tools.mods.network.relay","--session-dir",private],cwd=REPO)
        info=wait(private/"relay-status.json")
        guest.command(dict(op="join",invite=info["invite"],name="同游",version=1))
        player.send("resume",frames=4)
        local=wait(state)["view"]
        assert local["map"]=="M01_1"
        guest.command(dict(op="state",view=local))
        wait(frame,lambda row:len(row["ghosts"])==1)
        guest.command(dict(op="focus",active=True))
        guest.command(dict(op="chat",text="月下见"))
        guest.command(dict(op="focus",active=False))
        wait(frame,lambda row:any(m["text"]=="月下见" for m in row["chat"]))
        # Stop at the first submitted chat+marker frame. A later frame can be
        # legitimately occluded by a cutscene or a paused client's timeout.
        same=capture(2,2,1)
        guest.command(dict(op="state",view=dict(local,map="Q01_Q01")))
        wait(frame,lambda row:not row["ghosts"])
        hidden=capture(0,1,3)
        guest.command(dict(op="disconnect"))
        wait(frame,lambda row:not any(m["online"] and not m["host"] for m in row["members"]))
        guest.command(dict(op="reconnect"))
        guest.command(dict(op="state",view=local))
        wait(frame,lambda row:bool(row["ghosts"]))
        returned=capture(1,2,3)
        player.verify_inputs()
        evidence=dict(scope="TLS loopback",same=same["capture"],different=hidden["capture"],
                      reconnect=returned["capture"],map=local["map"],
                      draws=[row["submissions"] for row in (same,hidden,returned)])
        (folder/"evidence.json").write_text(json.dumps(evidence,indent=2),encoding="utf-8")
        print(json.dumps(evidence))
    finally:
        guest.close()
        player.close()
        config.unlink(missing_ok=True)
        if relay:
            try:relay.wait(5)
            except subprocess.TimeoutExpired:relay.terminate();relay.wait(5)
        (private/"relay-status.json").unlink(missing_ok=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("profile","output","exe","data","slot"):
        p.add_argument("--"+key,type=Path,required=True)
    verify(p.parse_args())
