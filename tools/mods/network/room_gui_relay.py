"""Two sealed GUI members, one non-rendering TLS test host and an opaque localhost broker."""
import asyncio
import contextlib
import ipaddress
import json
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import threading
import time
from unittest.mock import patch
from types import SimpleNamespace

import room_rendezvous as broker
from room_desktop import Client, window, post
from assemble import check, save, read, sha
from live import displays

OWNER="beifeng7p.parallel"
PIN="4cd96e5c27d1426296156027511984abeaee573a5eb0f3e3669409f4e7760317"
IP="127.0.0.1"
PORT="tcp:47462"
MARK="network/room submitted=1"
GONE="network/room submitted=0"
ROOT=Path(__file__).resolve().parents[3]


def validate(profile,lock):
    options={"address":IP,"lan":True}
    check(profile==dict(base="pal4.base",enabled=[OWNER],settings={OWNER:options}) and
          lock["settings"][OWNER]==options and lock["base"]=="pal4.base" and
          set(lock["packages"])=={"pal4.base",OWNER} and lock["providers"]["room.policy"]==[OWNER] and
          lock["resources"]["network/room"]==OWNER and not lock["degraded"] and
          re.fullmatch("[a-f0-9]{64}",lock.get("saveBranch","")), "need fresh prepare --relay lock")


def positions(rows, mobile, pc):
    check(len(rows)==2 and all(r["scene"]=="M01_1" for r in rows),"missing room poses")
    coords=[[r[k] for k in ("x","y","z")] for r in rows]
    # App renders floats and formats status with limited decimal precision.
    check(math.dist(mobile,pc)>1.0 and math.dist(*coords)>1.0,"overlapping players")
    errors=[math.dist(coords[0],mobile),math.dist(coords[1],pc)]
    check(max(errors)<.12,"room positions disagree with player state")
    return dict(android=mobile,windows=pc,orderedPeers=coords,error=errors)


@contextlib.contextmanager
def localhost():
    """Own the broker lifecycle. No reuse of an arbitrary serving process."""
    ready=threading.Event()
    state=SimpleNamespace(error=None, joined=0,hosts=0,rx=[0,0],tx=[0,0],departed=[False,False])

    class MeteredHub(broker.Hub):
        def register(self,link,side,tag):
            super().register(link,side,tag)
            if side==b'H':state.hosts+=1
            else:state.joined+=1
            if link.peer:
                guest=link if side==b'J' else link.peer
                guest.slot=guest.peer.slot=state.joined-1
                # Standby is created before any player is allowed to join.
                if side==b'H':guest.slot=guest.peer.slot=guest.ordinal

    class MeteredLink(broker.Link):
        def connection_lost(self,exc):
            if self.side==b"J" and hasattr(self,"slot") and 0<=self.slot<2:
                state.departed[self.slot]=True
            super().connection_lost(exc)

        def data_received(self,data):
            if self.peer and 0<=self.slot<2:
                hits=state.rx if self.side==b'H' else state.tx
                hits[self.slot]+=len(data)
            super().data_received(data)
            if self.side==b'J' and not hasattr(self,"ordinal"):
                self.ordinal=state.joined-1

    async def work():
        state.loop=asyncio.get_running_loop()
        state.stop=asyncio.Event()
        hub=MeteredHub([ipaddress.IPv4Network("127.0.0.1/32")])
        check(broker.PORT==47462,"port drift")
        listener=await state.loop.create_server(lambda:MeteredLink(hub),IP,47462,reuse_address=False)
        async with listener:
            ready.set()
            try:
                while not state.stop.is_set():
                    await asyncio.sleep(.2)
                    hub.tick()
            finally:
                for link in list(hub.live):link.close()

    def thread():
        try:asyncio.run(work())
        except BaseException as ex:state.error=ex
        finally:ready.set()

    worker=threading.Thread(target=thread,daemon=True)
    worker.start()
    check(ready.wait(10) and not state.error and worker.is_alive(),"localhost broker failed (47462 busy?)")
    try:yield state
    finally:
        if worker.is_alive():state.loop.call_soon_threadsafe(state.stop.set)
        worker.join(8)
        check(not worker.is_alive() and state.error is None,"localhost broker failed")


def wait(fn,label,limit=30):
    end=time.monotonic()+limit
    while time.monotonic()<end:
        value=fn()
        if value:return value
        time.sleep(.25)
    raise RuntimeError("timeout "+label)


class Desktop(Client):
    def select_relay(self):
        self.click(343,104)
        self.step(30)
        _,send=window(self.process)
        for ch in IP:send(0x102,ord(ch),1)
        self.step(24)
        self.click(254,154)
        self.step(35)

    def image(self,label):
        image=self.logs/"frame.bmp"
        check(not image.exists(),"stale PC capture")
        post(self.process,123,88,True)
        post(self.process,123,88,False)
        def frame():
            self.step()
            try:data=image.read_bytes()
            except OSError:return False
            return data[:2]==b'BM' and len(data)>54 and len(data)==int.from_bytes(data[2:6],"little")
        wait(frame,"PC capture "+label,20)
        image.rename(self.folder/(label+".bmp"))
        self.shot(label)


def provision(a,lab):
    # Reuse replay.py's APK/UI/CPK and signed instrumentation setup, but
    # stop before any automatic battle route. Use only the nonce trial branch.
    class Prepared(Exception):pass
    adb=lab.adb
    def intercept(*args,**kw):
        if args[:3]==("shell","am","start"):
            check(args[3:6]==("-W","-n",lab.PACKAGE+"/org.pal4.port.VulkanActivity"),"unexpected launch")
            run=args[args.index("route_run")+1]
            check(re.fullmatch("[a-f0-9]{32}",run),"no trial ID")
            raise Prepared(run)
        return adb(*args,**kw)
    argv=["replay.py","--route","--restart-lab","--serial",a.serial,"--avd",a.avd,"--adb",a.adb,
          "--output",a.out/"device","--data",a.data,"--ui",a.ui,"--fixture",a.fixture,"--seal",a.seal,
          "--slot",a.slot,"--instrument-apk",a.instrument_apk]
    try:
        with patch.object(lab,"adb",intercept),patch.object(sys,"argv",list(map(str,argv))):lab.main()
    except Prepared as ex:return str(ex)
    raise RuntimeError("missing private route preparation")


def run(a,lab):
    check(a.dual and a.panel_left==260 and a.serial=="emulator-5596" and a.avd=="vklibrary",
          "requires --dual and dedicated vklibrary 5596")
    check(not a.out.resolve().is_relative_to(ROOT) and not a.out.exists() and
          all(not a.out.resolve().is_relative_to(p.resolve()) for p in
              (a.seal,a.fixture,a.data,a.slot.parent,a.ui)),"new isolated evidence folder required")
    check(a.slot.stat().st_size==38344 and not a.slot.is_symlink() and sha(a.slot)==PIN,"wrong M01 slot")
    lock=read(a.fixture/"profile.lock")
    profile=read(a.fixture/"profile.json")
    validate(profile,lock)
    digest=sha(a.fixture/"profile.lock")
    for name,pkg in lock["packages"].items():
        check(sha(a.fixture/"library"/(name+".p4mod"))==pkg["digest"],"staged package mismatch")
    for key in list(os.environ):
        if key.upper().startswith(("ADB_","ANDROID_SERIAL","ANDROID_ADB_","PAL4_","SDL_","VK_")):
            os.environ.pop(key)
    a.out.mkdir(parents=True)
    package=lab.PACKAGE
    check(package=="org.pal4.port.vkmods.library","wrong lab application")
    app=package+"/org.pal4.port.VulkanActivity"
    rid=provision(a,lab)
    dev=a.out/"device"
    check(read(dev/"live-lock.json")==lock and read(dev/"profile.json")==profile and
          "PASS replay prepared lock="+digest in (dev/"setup.txt").read_text("utf8"),"device profile")
    adb=lab.adb
    android=lambda path:lab.remote_private(path)
    remote="files/mods/play/trial/"+rid
    private=lambda *args:adb("shell","run-as",package,*args).strip()
    def identity():
        check(adb("emu","avd","name").splitlines()[0].strip()==a.avd,"switched AVD")
        marker=json.loads(adb("exec-out","cat","/sdcard/Android/data/"+package+"/files/pal4-replay-marker.json",binary=True))
        check(marker["schema"]==1 and marker["package"]==package and marker["avd"]==a.avd,"AVD marker")
    identity()
    check(PORT not in adb("reverse","--list").split(),"existing reverse mapping")
    private("mkdir","-p","files/mods/play/trial")
    private("mkdir",remote)
    private("mkdir",remote+"/save")
    private("cp","files/vk-routes/"+rid+"/save/0.dat",remote+"/save/0.dat")
    check(private("sha256sum",remote+"/save/0.dat").split()[0]==PIN,"trial input changed")
    desktop=Desktop(a)
    check(desktop.lock==digest,"PC lock")
    setup=read(dev/"start.json")
    check(setup["run"]==rid and setup["lock"]==digest and setup["apk"]==read(a.seal/"seal.json")["files"]["android/base.apk"]["sha256"],"seal")
    started=int(float(setup["deviceTime"])*1000)-5
    logpath="files/vulkan-logs/"
    def current():
        try:
            session=json.loads(android("files/mods/last-session.json"))
            info=json.loads(android(logpath+"status.json"))
            if (session["status"]=="mounted" and session["timeMs"]>=started and
                session["lockSha256"]==digest and session["packages"]==lock["packages"] and
                info["world"]=="M01" and str(info["scene"])=="1" and info["application_state_id"]==1 and
                info["story"]==10600 and info["gl_error"]==0 and info.get("render_player_position") and
                int(private("stat","-c","%Y",logpath+"status.json"))>=started//1000):
                return session,info
        except (RuntimeError,ValueError,KeyError,TypeError):return None
    def front():
        identity()
        check(adb("shell","pidof","-s",package).strip()==pid,"wrong Android process")
        check(any("mCurrentFocus=" in line and re.search(re.escape(app)+r"(?=[ }])",line) for line in
                  adb("shell","dumpsys","window").splitlines()),"wrong Android focus")
        check(any(("topResumedActivity" in line or "mResumedActivity" in line) and app in line
                  for line in adb("shell","dumpsys","activity","activities").splitlines()),"not top resumed")
    def capture(label):
        front()
        data=adb("exec-out","screencap","-p",binary=True)
        w,h=struct.unpack(">II",data[16:24])
        check(data.startswith(b"\x89PNG") and w>h>=480 and w<=4096,"landscape required")
        (a.out/(label+".png")).write_bytes(data)
        return min(w/800,h/600)
    def emit(command):
        front()
        mount=wait(current,"Android receipt",8)
        check(mount[0]["timeMs"]==session["timeMs"],"stale Android session")
        # Use shell stdin, not argv, for the transient invite. No output from
        # a failed input command or partially typed invitation is retained.
        guard=(f'test "$(pidof -s {package})" = "{pid}" && '
               f"dumpsys window | grep mCurrentFocus= | grep -F '{app}' >/dev/null && ")
        try:
            result=subprocess.run([a.adb,"-s",a.serial,"shell","-T","sh"],timeout=12,capture_output=True,
                                  input=(guard+"input "+command+" && echo VK_INPUT_OK\n").encode("ascii"))
        except Exception:raise RuntimeError("input dispatch error") from None
        check(not result.returncode and result.stdout.strip()==b"VK_INPUT_OK","Android input refused")
        time.sleep(.95)
    def tap(x,y):
        emit("touchscreen -d 0 tap %d %d"%(round(scale*(260+x)),round(scale*y)))
    def type_field(value):
        tap(343 if value==IP else 204,103)
        emit("text "+value)
        tap(254,154)
        wait(lambda:re.search(r"\bmInputShown=false\b",adb("shell","dumpsys","input_method")),"IME close",10)
    def trace():return android(logpath+"runtime.log").decode("utf8","replace")
    def reverse():
        return [r.split()[-2:] for r in adb("reverse","--list").splitlines() if PORT in r.split()]
    started_app=mapped=False
    try:
        save(a.out/"displays.json",displays())
        started_app=True
        launch=adb("shell","am","start","-W","-n",app,"--ei","modTrial","0","--es","modTrialNonce",rid)
        check("Status: ok" in launch and "Error:" not in launch,"Android trial")
        pid=adb("shell","pidof","-s",package).strip()
        check(pid.isdecimal(),"no PID")
        session,before=wait(current,"Android M01",110)
        save(a.out/"session.json",session)
        check(MARK not in trace(),"stale Android room")
        time.sleep(2)
        scale=capture("before")
        desktop.start()
        check(desktop.distance>1 and MARK not in desktop.trace(),"unmoved/stale desktop")
        # Host not started and reverse not installed when selecting the
        # relay; these two UI operations must not create a connection.
        type_field(IP)
        check(capture("relay")==scale,"display changed")
        desktop.select_relay()
        desktop.image("relay")
        with localhost() as counters:
            identity()
            adb("reverse","--no-rebind",PORT,PORT)
            mapped=True
            check(reverse()==[[PORT,PORT]],"reverse mapping mismatch")
            save(a.out/"reverse.json",dict(serial=a.serial,reverse=reverse()))
            edition=OWNER+"/"+lock["packages"][OWNER]["version"]+"/4"
            with subprocess.Popen([a.peer,"--private-rendezvous",edition],stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL,text=True) as host:
                try:
                    code=host.stdout.readline().strip()
                    check(re.fullmatch("[A-HJ-NP-Z2-9]{20}",code),"no test host")
                    wait(lambda:counters.hosts==1,"TLS standby")
                    type_field(code)
                    wait(lambda:counters.joined==1 and counters.hosts>=2 and
                         min(counters.rx[0],counters.tx[0])>0,"AVD TLS session",12)
                    desktop.join(code)
                    del code
                    def rendered():
                        desktop.step()
                        return MARK in desktop.trace() and MARK in trace()
                    wait(rendered,"mutual peer submissions")
                    time.sleep(.9)
                    check(counters.joined==2 and counters.hosts>=3 and min(counters.rx+counters.tx)>0,
                          "not two relayed streams")
                    check(capture("paired")==scale,"display changed")
                    desktop.image("paired")
                    session2,paired=wait(current,"current member")
                    check(session2["timeMs"]==session["timeMs"] and desktop.state["story"]==10600 and
                          desktop.state["gl_error"]==0,"session drift")
                    save(a.out/"paired.json",paired)
                    pcpos=desktop.state["render_player_position"]
                    tap(160,103)
                    wait(lambda:GONE in desktop.trace().split(MARK)[-1],"mobile peer removal",14)
                    # The departing client clears its render lease, not a zero draw.
                    wait(lambda:counters.departed[0],"Android stream departure",14)
                    check(not counters.departed[1],"desktop also left prematurely")
                    desktop.image("after")
                    desktop.leave()
                    output,_=host.communicate(timeout=15)
                    check(host.returncode==0 and "PASS private relay disconnected" in output,"test host exit")
                    wait(lambda:all(counters.departed),"both streams released",5)
                    rows=[json.loads(l[5:]) for l in output.splitlines() if l.startswith("pose ")]
                    proof=positions(rows,paired["render_player_position"],pcpos)
                    save(a.out/"pose.json",dict(raw=rows,**proof))
                    capture("after")
                    check(reverse()==[[PORT,PORT]],"reverse lost")
                finally:
                    if host.poll() is None:host.terminate()
                    host.wait(timeout=10)
        check(sha(a.slot)==sha(desktop.save)==PIN,"source slot changed")
        sub=".pal4-profiles/"+lock["saveBranch"]+"/save"
        for directory in ("save",sub):
            check(private("sha256sum",remote+"/"+directory+"/0.dat").split()[0]==PIN and
                  [s for s in private("ls","-1",remote+"/"+directory).splitlines() if s.endswith(".dat")]==["0.dat"],
                  "Android DAT changed")
            folder=desktop.save.parent.parent/directory
            check(sha(folder/"0.dat")==PIN and list(folder.glob("*.dat"))==[folder/"0.dat"],"PC DAT changed")
        for name in ("runtime.log","status.json"):
            (dev/name).write_bytes(android(logpath+name))
    finally:
        try:
            desktop.close()
        finally:
            try:
                if mapped:
                    identity()
                    check(reverse()==[[PORT,PORT]],"refusing to change foreign reverse")
                    adb("reverse","--remove",PORT)
                    check(not reverse(),"stale reverse")
            finally:
                if started_app:
                    identity()
                    adb("shell","am","force-stop",package)
    save(a.out/"receipt.json",dict(protocol="P4R1",realGuiMembers=2,capacity=3,testHostActors=0,
        loopback=True,independentWAN=False,payloadDecryptionAtBroker=False,pairedStreams=counters.joined,
        hostBytes=counters.rx,guestBytes=counters.tx,slot=PIN,lock=digest,apk=setup["apk"],run=rid,
        reverseRemoved=True,peer=sha(a.peer),instrument=sha(a.instrument_apk),positions=proof))
