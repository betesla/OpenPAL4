"""One private VK preview process. Never attach to an installed player's process."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid

from project import ProjectError, sha

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / "combat"))
from live import displays

def atomic(path, value):
    temp = path.with_suffix("." + uuid.uuid4().hex + ".tmp")
    temp.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")
    temp.replace(path)


def require(condition, code, detail, **facts):
    if not condition:
        raise ProjectError(code, detail, **facts)


class Player:
    def __init__(self, session, exe, data, slot, visible=False, story=False, *, ghost=None, inspection=False,
                 inputs=None,waypoints=None):
        self.session, self.exe, self.data = session, exe, data
        self.visible, self.story = visible, story
        self.ghost = ghost
        self.inspection=inspection
        self.process = None
        self.epoch = 0
        self.checkpoint = session / "checkpoint"
        self.checkpoint.mkdir()
        fixtures = REPO / "game/tests/routes/vk_story_fixtures"
        points = (fixtures / "m01_cave_memory_near_waypoints.txt" if story
                  else HERE.parent / "combat/m01-field.txt")
        self.inputs = {}
        files=[(slot,"0.dat")]
        if not inspection or inputs is not None:
            files.extend([(inputs or fixtures / "opening_inputs.txt","inputs.txt"),(waypoints or points,"route.txt")])
        for path, name in files:
            dest = self.checkpoint / name
            shutil.copyfile(path, dest)
            self.inputs[name] = sha(dest.read_bytes())

    @property
    def alive(self):
        return self.process is not None and self.process.poll() is None

    def close(self):
        if self.alive:
            self.process.terminate()
            self.process.wait(15)

    def start(self, candidate):
        require(not self.alive, "player.running", "A preview process is already active")
        monitors = displays()
        self.epoch += 1
        self.last_activation_frame = -1
        self.root = root = self.session / ("player-%03d" % self.epoch)
        private, logs = root / "private", root / "logs"
        (private / "save").mkdir(parents=True)
        logs.mkdir()
        for name, digest in self.inputs.items():
            source = self.checkpoint / name
            require(sha(source.read_bytes()) == digest, "checkpoint.changed", name)
            shutil.copyfile(source, private / "save/0.dat" if name == "0.dat" else root / name)
        env = {k:v for k,v in os.environ.items() if not k.upper().startswith(("PAL4_", "VK_", "SDL_"))}
        env.update(__COMPAT_LAYER="HIGHDPIAWARE", PAL4_TEST_DISPLAY="1", PAL4_MOD_ROOT=candidate["root"],
                   PAL4_MOD_DEV=str(root), PAL4_MOD_LOG=str(root / "hits.jsonl"), PAL4_TRACE_NORMAL_ATTACK="1")
        if self.ghost is not None:
            env["PAL4_GHOST_SESSION"] = str(self.ghost.resolve(strict=True))
            env["PAL4_GHOST_TRACE"] = "1"
        args = [self.exe, *([] if self.visible else ["--hidden"]), "--data", self.data, "--logs", logs,
                "--test-game-seed", "1", "--save-root", private, "--load-slot", "0",
                "--test-combat-inputs", "--test-combat-seed", "1", "--audio-backend", "null"]
        if "inputs.txt" in self.inputs:
            args+=["--route",root/"inputs.txt","--route-waypoints",root/"route.txt","--test-route-camera-relative"]
        if self.inspection and os.environ.get("PAL4_MOD_NO_INSET")=="1":
            env["PAL4_MOD_NO_INSET"]="1"
        if self.inspection:
            env["PAL4_PC_LIVE_WAYPOINTS"]="1"
        else:
            args+=["--test-combat-normal","--test-combat-input-interval","3"]
        if self.story:
            args += ["--test-position-scene", "M01/1", "--test-position", "440.653", "-65", "-780.273",
                     "--test-combat-policy", "m01-first", "--test-chapter-story",
                     "--test-story-speed-10x", "--test-combat-speed-10x"]
        atomic(root / "preview.json", dict(displays=monitors, command=list(map(str, args)), lock=candidate["digest"]))
        with (root / "stdout.log").open("wb") as out, (root / "stderr.log").open("wb") as err:
            self.process = subprocess.Popen(args, cwd=REPO, env=env, stdout=out, stderr=err)
        try:
            state = self.send("status")
            require(state["paused"] and state["lockSha256"] == candidate["digest"],
                    "player.identity", "Unexpected initial player state")
            self.check_display()
            return state
        except BaseException:
            self.close()
            raise

    def check_display(self):
        log = (self.root / "logs/runtime.log").read_text("utf-8", errors="replace")
        display = next((line for line in log.splitlines() if line.startswith("test_display ")), "")
        require("desktop=3840x2160" in display and "saved_display_restore=skipped" in display,
                "display.mismatch", display)
        return display

    def verify_inputs(self):
        for name, digest in self.inputs.items():
            file = self.root / ("private/save/0.dat" if name == "0.dat" else name)
            require(sha(file.read_bytes()) == digest, "checkpoint.changed", name)

    def send(self, op, **params):
        require(self.alive, "player.exited", "VK preview stopped; restore the last working version")
        ident = uuid.uuid4().hex
        reply = self.root / "reply.json"
        require(not reply.exists(), "player.stale", "Unexpected VK reply")
        atomic(self.root / "command.json", dict(op=op, id=ident, **params))
        end = time.monotonic() + 150
        while True:
            if reply.is_file():
                try:
                    result = json.loads(reply.read_bytes())
                    reply.unlink()
                    break
                except PermissionError:  # rename handle has not yet closed
                    pass
            require(self.alive, "player.exited", "VK exited before " + op, exitCode=self.process.returncode,
                    logs=str(self.root))
            if time.monotonic() > end:
                self.close()  # no late reply may be mistaken for a future operation
                raise ProjectError("player.timeout", "Preview stalled during " + op, logs=str(self.root))
            time.sleep(.008)
        require(result.get("id") == ident, "player.stale", "VK receipt ID mismatch")
        if "error" in result:
            error = result["error"]
            raise ProjectError(error["code"], error["message"], native=error, scene=result.get("scene"))
        if op=="apply":
            # A new lock does not make the previously rendered frame its own.
            self.last_activation_frame=result["frame"]
        if result.get("frame",-1)<=getattr(self,"last_activation_frame",-1):
            result.pop("visual",None)
            if op=="visual":
                raise ProjectError("visual.stale","Activation has not presented yet; use visual.wait")
        return result
