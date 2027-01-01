"""Replay an actual encounter. Uses S3 private VK receipts and real actor records."""
from pathlib import Path
import argparse
import json
import sys
import uuid

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/"dev"))
sys.path.insert(1,str(HERE.parent/"combat"))
from player import Player


def run(a,name):
    root=a.sets/name
    plan=json.loads((root/"plan.json").read_bytes())
    dst=a.output/name
    dst.mkdir(parents=True,exist_ok=False)
    player=Player(dst,a.exe,a.data,a.slot)
    try:
        player.start(dict(root=str(root),digest=plan["lockSha256"]))
        receipt=player.send("replay",hits=1,runId=uuid.uuid4().hex)
        (dst/"hit.json").write_text(json.dumps(receipt,indent=2),encoding="utf-8")
        player.check_display()
        player.verify_inputs()
        logs=player.root/"logs"
        snapshots=(logs/"combat-inputs.jsonl").read_text("utf-8").splitlines()
        roles=set()
        for line in snapshots:
            for actor in json.loads(line).get("actors",[]):
                if actor["player"]:
                    roles.add(actor["record_id"])
        expected={1001} if name=="classic" else {1001,1002,1003,1004}
        assert roles==expected,(roles,expected)
        if name!="classic":
            assert "limit=4 hud=1" in (logs/"runtime.log").read_text("utf-8",errors="replace")
        events=[json.loads(row) for row in (player.root/"hits.jsonl").read_text("utf-8").splitlines()]
        hit=next(item for item in events if item["event"]=="hit" and item["runId"]==receipt["runId"])
        assert hit["lock"]==plan["lockSha256"]
        if name=="chain":
            assert hit["provider"]=="demo.tactics" and any(
                item.get("interface")=="combat.chain" and item.get("provider")=="demo.link" and
                item["result"]==item["input"]+1 for item in hit["trace"])
        else:
            assert hit["provider"]=="pal4.base"
        print(name,sorted(roles),receipt["frame"],receipt.get("capture"),flush=True)
    finally:
        player.close()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("exe","data","sets","output","slot"):
        p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--names",nargs="+",default=["classic","four","chain"])
    args=p.parse_args()
    for name in args.names:
        run(args,name)
