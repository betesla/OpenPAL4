"""State-triggered inputs; reuse original P10 replay entry points and all their guards."""
import importlib.util
import sys, subprocess, time, types
import json
from fixture import need

def module(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
    return m

def last(events):
    for line in reversed(events.splitlines()[-24:]):
        if line.startswith(b'{"frame":'):
            try:return json.loads(line)
            except ValueError:continue
    return {}

class Inputs:
    def __init__(self,case,out):
        self.case=case;self.out=out;self.actions=[];self.done=case not in ('skip','cancel','restore','manual','defer')
        self.last=0
    def tick(self,events,trace,send,now):
        if self.done or now-self.last<.25:return
        row=last(events)
        phase=row.get('system_phase',0)
        if row.get('application_state_id')!=3 or not 1<=phase<=5 or row.get('result_step') is not None:return
        if row.get('observation') in ('tutorial','choice','ending','target','target_wait') or row.get('selector_visible'):return
        key=None
        if self.case in ('skip','cancel'):
            if 'interaction combat prompt phase=' in trace:
                if 'interaction combat confirmed' in trace or 'interaction combat cancelled' in trace:return
                key='Enter' if self.case=='skip' else 'Escape'
                self.done=True
            elif not self.actions or (now-self.last>1.2 and len(self.actions)<3):key='Escape'
        elif self.case=='defer':
            key='F10';self.done=True
        elif phase>=2:
            if 'battle.director commit' in trace or 'battle.framework cancel' in trace:return
            if self.case=='restore':
                key='Escape';self.done=True
            elif self.case=='manual' and len(self.actions)<240:key='Enter'
        if not key:return
        send(key)
        self.last=now
        self.actions.append(dict(frame=row['frame'],phase=phase,key=key))
        with (self.out/'driver-keys.jsonl').open('a',encoding='ascii') as f:f.write(json.dumps(self.actions[-1])+'\n')
    def verify(self):
        if self.case in ('skip','cancel','restore','defer','manual'):
            need(self.actions and (self.case=='manual' or self.done),'no input delivered')

def pc(a,case,out,plan,slot,exe):
    m=module('p10',a.mods/'ports/p10/replay.py')
    controls=Inputs(case,out)
    if not controls.done:
        from pacing import post
        class Player(subprocess.Popen):
            def wait(self,timeout=None):
                if not getattr(self,'observing',False):
                    self.observing=True
                    limit=time.monotonic()+(timeout or 355)
                    while self.poll() is None and time.monotonic()<limit and not controls.done:
                        def send(key):
                            vk,scan={'Escape':(27,1),'Enter':(13,28),'F10':(121,68)}[key]
                            post(self,vk,scan,True);post(self,vk,scan,False)
                        def tail(file):
                            try:
                                with (out/'logs'/file).open('rb') as f:
                                    f.seek(max(0,f.seek(0,2)-65536))
                                    return f.read()
                            except FileNotFoundError:return b''
                        controls.tick(tail('combat-inputs.jsonl'),tail('runtime.log').decode('utf8','replace'),send,time.monotonic())
                        time.sleep(.05)
                    timeout=max(.1,limit-time.monotonic())
                return super().wait(timeout)
        # Only change the imported replay's Popen binding, never the global subprocess module.
        m.subprocess=types.SimpleNamespace(Popen=Player,STDOUT=subprocess.STDOUT)
    m.play(types.SimpleNamespace(seal=a.seal,profile=plan,exe=exe,slot=slot,data=a.data,
        out=out,frames=0,combat_seed=a.seed,normal_clock=True,catalog=False,require_save=False,inspect=None))
    controls.verify()

def android(a,case,out,plan,slot):
    m=module('p10android',a.mods/'ports/android_game/replay.py')
    controls=Inputs(case,out)
    if not controls.done:
        remote=m.remote_private
        def observed(path):
            raw=remote(path)
            if path.endswith('/logs/combat-inputs.jsonl') and not controls.done and b'"application_state_id":3' in raw:
                # Never inject on collection or after an observed result.
                if b'scene_return' in raw or b'end_sequence' in raw or (out/'screen.png').is_file():return raw
                try:trace=remote(path.rsplit('/',1)[0]+'/runtime.log').decode('utf8','replace')
                except RuntimeError:return raw
                def send(key):
                    focus=m.adb('shell','dumpsys','window','displays')
                    if 'mCurrentFocus=' not in focus:focus=m.adb('shell','dumpsys','window','windows')
                    expected=m.PACKAGE+'/org.pal4.port.VulkanActivity'
                    need(any('mCurrentFocus=' in s and expected in s for s in focus.splitlines()),
                         'dedicated emulator Vulkan activity does not own input')
                    m.adb('shell','input','keyevent',{'Enter':66,'Escape':111,'F10':140}[key])
                controls.tick(raw,trace,send,time.monotonic())
            return raw
        m.remote_private=observed
        m.time=types.SimpleNamespace(monotonic=time.monotonic,time=time.time,
            sleep=lambda n:time.sleep(.25 if n==2 and not controls.done else n))
    args=['--route','--restart-lab','--seal',a.seal,'--adb',a.adb,'--serial',a.serial,'--avd',a.avd,
        '--fixture',plan,'--slot',slot,'--data',a.data,'--ui',a.ui,'--output',out,'--duration',a.duration,
        '--instrument-apk',a.instrument_apk,'--combat-seed',a.seed]
    old=sys.argv
    try:
        sys.argv=[m.__file__,*map(str,args)]
        m.main()
    finally:sys.argv=old
    controls.verify()
