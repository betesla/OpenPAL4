"""Only the session owner selects tools, seal, AVD, and disposable lab at startup."""
from pathlib import Path
import hashlib
import importlib.util
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
import uuid
import zipfile

from player import atomic, require
from project import ProjectError, run

MODS=Path(__file__).resolve().parents[1]


def digest(path):
    with path.open("rb") as src:
        return hashlib.file_digest(src,"sha256").hexdigest()


def read(path):
    return json.loads(path.read_bytes())


def identity(path,expected):
    require(path.is_file() and not path.is_symlink() and digest(path)==expected,
            "lab.identity","Unexpected or modified artifact",file=path.name)


def emulator(serial,avd):
    require(isinstance(serial,str) and re.fullmatch(r"emulator-[0-9]+",serial)
            and isinstance(avd,str) and re.fullmatch(r"[a-zA-Z0-9_-]+",avd),
            "lab.device","Only a named local emulator is allowed")


def pins(apk):
    with zipfile.ZipFile(apk) as bundle:
        index=json.loads(bundle.read("assets/mods/index.json"))
        base=index["base"]
        require(re.fullmatch(r"[a-z][a-z0-9_.-]{0,95}",base) and ".." not in base,
                "lab.base","Invalid base identity")
        row,=[r for r in index["packages"] if r["id"]==base]
        path="assets/mods/packages/"+base+".p4mod"
        require(bundle.getinfo(path).file_size==row["size"]<=128*1024*1024 and row["system"] is True,
                "lab.base","Invalid embedded base")
        blob=bundle.read(path)
        require(blob.startswith(b"P4MOD1\r\n") and len(blob)>76 and
                hashlib.sha256(blob).hexdigest()==row["sha256"] and
                re.fullmatch("[0-9a-f]{64}",row["key"]),"lab.base","Invalid base digest/key")
        return base,row["key"],blob


def bind_base(pin,folder,profile,trust):
    """Never sign AS the base author. The signed bytes are verified by 'plan'."""
    base,key,blob=pin
    require(profile["base"]==base,"lab.base","This lab only replays its bundled base")
    archive=folder/(base+".p4mod")
    local=archive.read_bytes()
    # P4MOD1 has exactly one trailing 64-byte Ed25519 signature.
    require(len(local)==len(blob) and local[:-64]==blob[:-64],"lab.base_changed",
            "Base payload differs from the sealed APK. Use matching sources/tools; edit an extension.")
    archive.unlink()  # break any potential link to the local build cache
    with archive.open("xb") as out:
        out.write(blob)
    trust[base]=key


def fixture(project,candidate,folder):
    project.verify(candidate)
    root=Path(candidate["root"])
    folder.mkdir()
    for name in ("trust.json","profile.json"):
        shutil.copyfile(root/name,folder/name)
    shutil.copytree(root/"library",folder/"library")
    # The host emits the canonical lock bytes. Never add a file to the immutable build.
    lock=folder/"profile.lock"
    applied=run([project.host,"apply",folder/"library",folder/"trust.json",folder/"profile.json",lock])
    require(applied["active"] and applied["lock"]==read(lock)==candidate["plan"]["lock"] and
            applied["lockSha256"]==candidate["digest"]==digest(lock),
            "lab.lock","Freshly activated fixture differs from the hot generation")
    project.verify(candidate)


def inspect(out,profile,android):
    # Reuse the native scene/lock/branch validators from library/tests.
    spec=importlib.util.spec_from_file_location("vk_compare_battle",MODS/"library/tests/compare_battle.py")
    checks=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(checks)
    result=checks.inspect(out,profile,android)
    logs=out if android else out/"logs"
    state=read(logs/"status.json")
    fps=state.get("fps")
    rows=checks.events(logs/"combat-inputs.jsonl")
    frames=[r["frame"] for r in rows if type(r.get("frame")) is int]
    require(frames and state["started"] and state["gl_error"]==0,"lab.player","Missing frame evidence")
    return result,dict(frameSpan=max(frames)-min(frames),events=len(rows),
                       lastReportedFps=fps if type(fps) in (float,int) and fps>0 and math.isfinite(fps) else None,
                       evidence=str(logs))


def validate(result,candidate,source):
    require(result["lock"]==candidate["digest"] and result["source"]==source and result["combatSeed"]==1,
            "lab.evidence","Lock, seed or private slot mismatch")


def parity(pc,android):
    fields=sorted(name for name in pc.keys()|android.keys()
                  if name not in pc or name not in android or pc[name]!=android[name])
    require(not fields,"lab.parity","Different observed outcomes",fields=fields)


class Lab:
    def __init__(self,path,options):
        cfg=read(path)
        require(not options.story and not getattr(options,"bridge",None)
                and cfg.get("disposableReplayLab") is True,"lab.opt_in",
                "Requires a field preview and explicit consent to replace the isolated lab profile")
        self.serial,self.avd=cfg["serial"],cfg["avd"]
        emulator(self.serial,self.avd)
        def local(key):
            value=Path(cfg[key])
            require(value.is_absolute() and not str(value).startswith(("\\\\","//")),
                    "lab.path","Expected an absolute local path",key=key)
            return value.resolve(strict=True)
        self.seal=local("seal")
        self.adb=local("adb")
        self.instrument=local("instrument")
        self.ui=local("ui")
        self.apk=self.seal/"android/base.apk"
        self.configHash=digest(self.seal/"seal.json")
        self.files=read(self.seal/"seal.json")["files"]
        self.exe=options.exe.resolve(strict=True)
        self.instrumentHash=cfg["instrumentSha256"]
        self.adbHash=digest(self.adb)
        self.check()
        self.pin=pins(self.apk)

    def check(self):
        identity(self.seal/"seal.json",self.configHash)
        identity(self.apk,self.files["android/base.apk"]["sha256"])
        for path in (self.exe,self.exe.with_name("pal4_combat_host.dll")):
            identity(path,self.files["windows/"+path.name]["sha256"])
        identity(self.instrument,self.instrumentHash)
        identity(self.adb,self.adbHash)

    def replay(self,session,profile,out,android):
        self.check()
        player=session.player
        expected=player.inputs
        slot=player.checkpoint/"0.dat"
        for path,name in [(slot,"0.dat"),(MODS/"combat/m01-field.txt","route.txt"),
                          (MODS.parents[1]/"game/tests/routes/vk_story_fixtures/opening_inputs.txt","inputs.txt")]:
            identity(path,expected[name])
        args=["--data",player.data,"--slot",slot,"--seal",self.seal,"--combat-seed","1"]
        if android:
            runner=MODS/"ports/android_game/replay.py"
            args+=["--fixture",profile,"--output",out,"--adb",self.adb,"--serial",self.serial,
                   "--avd",self.avd,"--instrument-apk",self.instrument,"--ui",self.ui,
                   "--route","--restart-lab","--duration","300"]
        else:
            runner=MODS/"ports/p10/replay.py"
            args+=["--profile",profile,"--out",out,"--exe",self.exe,"--normal-clock","--frames","0"]
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(("ADB_","ANDROID_ADB_","ANDROID_SERIAL",
             "PAL4_","VK_","SDL_"))}
        started=time.monotonic()
        with out.with_suffix(".log").open("xb") as log:
            proc=subprocess.run([sys.executable,"-B",runner,*args],env=env,stdin=subprocess.DEVNULL,
                                stdout=log,stderr=subprocess.STDOUT,timeout=900 if android else 540)
        require(not proc.returncode,"lab.replay","Player or verifier failed",log=str(out.with_suffix(".log")))
        elapsed=round((time.monotonic()-started)*1000)
        result,perf=inspect(out,profile,android)
        if android:
            receipt=read(out/"receipt.json")
            require(receipt["serial"]==self.serial and receipt["avd"]==self.avd and
                    receipt["apk"]==self.files["android/base.apk"]["sha256"],
                    "lab.identity","Wrong device or APK receipt")
        perf["endToEndMs"]=elapsed
        return result,perf

    def verify(self,session,previous,candidate,receipt):
        folder=session.root/"crosschecks"/uuid.uuid4().hex
        folder.mkdir(parents=True)
        touched=False
        source=session.player.inputs["0.dat"]
        phase="fixture"
        try:
            fixture(session.project,previous,folder/"previous")
            fixture(session.project,candidate,folder/"candidate")
            def live():
                session.project.verify(candidate)
                state=session.status()
                require(state["generation"]==receipt["nativeGeneration"] and state["paused"] and
                        session.project.revision()==candidate["revision"] and session.pid()==receipt["pid"],
                        "lab.stale","Editor, process or paused generation changed")
            live()
            phase="windows"
            pc,windows=self.replay(session,folder/"candidate",folder/"windows",False)
            validate(pc,candidate,source)
            live()
            phase="android"
            touched=True
            android,mobile=self.replay(session,folder/"candidate",folder/"android",True)
            validate(android,candidate,source)
            parity(pc,android)
            live()
            result=dict(verified=True,evidence=str(folder),windows=windows,android=mobile,
                        mode="pc-hot+two-isolated-cold-replays",actual=pc)
            atomic(folder/"verified.json",result)
            return result
        except Exception as error:
            rollback="not attempted"
            if touched:
                try:
                    session.project.verify(previous)
                    # Recreate it from the verified previous generation, not device caches.
                    fixture(session.project,previous,folder/"restore")
                    restored,_=self.replay(session,folder/"restore",folder/"restored",True)
                    validate(restored,previous,source)
                    rollback="previous lock replayed"
                except Exception as failure:
                    rollback="unconfirmed: "+str(failure)[:400]
            detail=error.diagnostic if isinstance(error,ProjectError) else dict(message=str(error)[:400])
            raise ProjectError("lab.failed","Cross-platform replay rejected",phase=phase,
                               evidence=str(folder),cause=detail,androidRecovery=rollback) from error
