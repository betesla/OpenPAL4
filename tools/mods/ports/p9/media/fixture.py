"""Private signed media fixture. Only generated silence and a moving test pattern."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

TOOLS = Path(__file__).resolve().parents[3]
BASE = "pal4.base"
OWNER = "demo.media"
WORDS = "P9 media route 10600"


def write(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2), encoding="utf8")


def require(ok, why):
    if not ok:
        raise RuntimeError(str(why)[:1000])


def request(*cmd):
    raw = subprocess.run(cmd, stdout=subprocess.PIPE)
    require(not raw.returncode, raw.stdout.decode("utf8", "replace"))
    value = json.loads(raw.stdout)
    if "ok" in value:
        require(value["ok"], value)
        return value["data"]
    return value


def dispatch(host, root, profile, lock):
    def call(op, **kw):
        proc.stdin.write(json.dumps(dict(op=op, **kw)).encode() + b"\n")
        proc.stdin.flush()
        reply = json.loads(proc.stdout.readline())
        require(reply["ok"], reply)
        return reply["data"]

    with subprocess.Popen([host, "session", root/"library", root/"trust.json"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            require(json.loads(proc.stdout.readline())["ok"], "session")
            call("activate", request="media1", profile=profile, lock=lock)
            reply = call("ui.action", owner=OWNER, handler="pulse", value=41)
            require(reply["result"] == 42, reply)
            call("activate", request="media2", profile=dict(base=BASE, enabled=[]))
        finally:
            proc.stdin.close()


def build(a):
    root = a.out
    require(not root.exists() and not root.is_relative_to(TOOLS.parents[1]), "choose a fresh private output outside source tree")
    lib = root/"library"
    lib.mkdir(parents=True)
    project = root/"author"
    content = project/"content"
    content.mkdir(parents=True)
    (project/"src").mkdir()
    (project/"src/main.ts").write_text(
        "function init():number{return 0;}\nfunction pulse(value:number):number{return value+1;}\n", "utf8")
    ffmpeg = [a.ffmpeg, "-nostdin", "-loglevel", "error", "-filter_threads", "1", "-f", "lavfi", "-i"]
    subprocess.run(ffmpeg + ["anullsrc=r=48000:cl=stereo", "-t", "2", "-c:a", "libmp3lame",
                             "-threads", "1", content/"probe.mp3"], check=True)
    subprocess.run(ffmpeg + ["testsrc2=size=320x240:rate=24", "-t", "6", "-an", "-c:v", "mpeg4",
                             "-threads", "1", "-movflags", "+faststart", content/"chart.mp4"], check=True)
    docs = {
        "ui/layers/status": dict(format=1, z=12, controls=[
            dict(id="probe", text="P9 MEDIA", rect=[305, 32, 190, 42], action="pulse", value=41,
                 background="#163b5aff", color="#ffffff", fontSize=18)]),
        "ui/layout/dialog": dict(format=1, document="ScenarioDialog.rml",
            edits=[dict(control="EditDialog", background="#143742cc")]),
        "media/voices/m01": dict(format=1, finish=True, dedupMs=10000,
            lines=[dict(text=WORDS, voice="p9_probe")]),
        "media/movie/pal4a.bik": dict(format=1, sources=[
            dict(member="movies/chart.mp4", codec="mp4")]),
        "story/nodes/mediaprobe": dict(format=1, module="M01", entry="func2003", mode="before",
            when=[{"global": 0, "cmp": "eq", "value": 10600}],
            anchor=dict(op="giFlashOutBlack", occurrence=0, count=1, expected=[1.5, True, True]),
            steps=[dict(op="dialogue", text=WORDS), dict(op="dialogue", text=WORDS),
                   dict(op="wait", seconds=0.2), dict(op="resume")])
    }
    resources = {"vfs/palsound/p9_probe.mp3": "content/probe.mp3", "vfs/movies/chart.mp4": "content/chart.mp4"}
    for i, (key, value) in enumerate(docs.items()):
        resources[key] = f"content/{i}.json"
        write(project/resources[key], value)
    caps = ["vk." + s + "@1" for s in ("resource.overlay", "story.compose", "ui.layers", "ui.layout", "voice.route", "movie.source")]
    write(project/"mod.json", dict(format=1, id=OWNER, version="1.0.0", hostApi="^1.0.0", role="extension",
        requires=dict(packages={BASE: "^1.0.0"}, capabilities=caps), resources=resources,
        entry="src/main.ts", provides={"ui.actions": dict(version="1.0.0", multi=True, methods=["pulse"])}))
    report = request(sys.executable, "-B", TOOLS/"build.py", project, lib/(OWNER+".p4mod"), "--host", a.host, "--key", a.key)
    shutil.copyfile(a.base/"library/pal4.base.p4mod", lib/"pal4.base.p4mod")
    write(root/"trust.json", {BASE: json.loads((a.base/"trust.json").read_bytes())[BASE], OWNER: report["publicKey"]})
    profile = dict(base=BASE, enabled=[OWNER])
    write(root/"profile.json", profile)
    args = [lib, root/"trust.json", root/"profile.json", root/"profile.lock"]
    receipt = request(a.host, "apply", *args)
    require(request(a.host, "replay", *args)["lockSha256"] == receipt["lockSha256"], "replay")
    lock = json.loads(args[-1].read_bytes())
    require(all(lock["resources"][k] == OWNER for k in resources), "incomplete media ownership")
    write(root/"lock.json", lock)
    dispatch(a.host, root, profile, lock)
    print("PASS signed media + action + disable", receipt["lockSha256"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    for name in ("host", "base", "key", "out"):
        parser.add_argument("--"+name, type=lambda p:Path(p).resolve(), required=True)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    build(parser.parse_args())
