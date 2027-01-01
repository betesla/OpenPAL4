"""Private PAL4 actor/field camera evidence; imported tools stay read-only."""
from pathlib import Path
import argparse, hashlib, importlib.util, json, math, os, re, shutil, struct, subprocess, sys, time, uuid
from unittest.mock import patch

sys.dont_write_bytecode=True
BASE=Path(__file__).resolve().parent
REPO=BASE.parents[3]
TOOLS=REPO/'tools/mods'
SOURCES={'106':('10.dat','e406b96250cbb69d57e07b6130deb1da4f673ce1d8e6f076863b17de6ad11a64'),
         '107':('11.dat','57ff0348e3a94dd4ae5672d4105b2c80f74bdfc3dec439d4fb14b7ca8e0b34c0')}
MOTION='beifeng7p.motion'
PEAR='beifeng7p.lm107_pearsnow'
TRIPO='beifeng7p.lm107_tripo'
CASES={'wardrobe':['aither.wardrobe'],'stock':[],'motion':[MOTION],'tripo':[TRIPO,MOTION],'pear':[PEAR,MOTION],
       'tripo-plain':[TRIPO],'pear-plain':[PEAR],'drive':[MOTION,'dbqw.cam_follow']}
sys.path[:0]=list(map(str,[TOOLS/'library',TOOLS/'dev',TOOLS/'combat']))
def check(test,message):
    if not test:raise RuntimeError(message)
def read(path):return json.loads(path.read_bytes())
def write(path,value):path.write_text(json.dumps(value,indent=2,ensure_ascii=False,allow_nan=False)+'\n','utf-8')
def sha(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def text(path):return path.read_text('utf8',errors='replace')
def fresh(p):
    check(not p.exists() and not p.resolve().is_relative_to(REPO.resolve()),'new private directory required')
    p.mkdir(parents=True)
def load(name,file):
    spec=importlib.util.spec_from_file_location(name,file)
    mod=importlib.util.module_from_spec(spec)
    sys.modules[name]=mod;spec.loader.exec_module(mod);return mod
def sealed(seal,*files):
    s=read(seal/'seal.json')['files']
    for f in files:check(sha(seal/f)==s[f]['sha256'],'seal mismatch: '+f)
    return {f:s[f]['sha256'] for f in files}
def slot(slots,model):
    file,digest=SOURCES[model]
    p=slots/file
    check(sha(p)==digest and struct.unpack_from('<I',p.read_bytes(),48)[0]==10600,'wrong private M01 source')
    return p
def prepare(a):
    from assemble import profile
    matrix=load('actor_matrix',TOOLS/'library/tests/matrix.py')
    info=sealed(a.seal,'windows/pal4_mod.exe')
    entries=read(a.dist/'index.json')['entries']
    for model in SOURCES:slot(a.slots,model)
    plans={}
    for case in a.cases:
        plans[case]=matrix.installation(entries,CASES[case])
    fresh(a.suite)
    for case,enabled in plans.items():
        settings={MOTION:{'diagnostics':1}} if MOTION in enabled else None
        target=a.suite/case
        result=profile(a.seal/'windows/pal4_mod.exe',a.base,a.dist,target,enabled,settings)
        write(target/'actor-plan.json',dict(case=case,cli=info,lock=result['lockSha256'],enabled=enabled,
            archiveSha256={p.name:sha(p) for p in (target/'library').glob('*.p4mod')},gameplayVerified=False))
def identity(a):
    check(not (a.case.startswith('pear') and a.model!='107'),'pear is a 107-only body')
    a.profile=a.suite/a.case
    report=read(a.profile/'actor-plan.json')
    check(report['case']==a.case and report['cli']==sealed(a.seal,'windows/pal4_mod.exe'),'prepare again with this freeze')
    check(report['archiveSha256']=={p.name:sha(p) for p in (a.profile/'library').glob('*.p4mod')},'profile changed')
    a.slot=slot(a.slots,a.model)
    a.digest=report['lock']
    check(sha(a.profile/'profile.lock')==a.digest,'profile lock changed')
    a.lock=read(a.profile/'profile.lock')
    a.prefix='actors/palactor/'+a.model+'/'
    a.key=a.prefix+a.model+'.dff'
    a.shadow=a.prefix+a.model+'_shadow.dff'
    a.motion=MOTION in CASES[a.case]
    a.owner=PEAR if PEAR in CASES[a.case] else TRIPO if TRIPO in CASES[a.case] else None
    check(a.lock['resources'].get(a.key)==a.owner,'unexpected body owner')
    if a.motion:check(a.lock['settings'][MOTION]['diagnostics']==1,'no motion telemetry')
    fresh(a.out)
    a.record=dict(command=a.command,case=a.case,model=a.model,mode=a.mode,slot=sha(a.slot),
        lock=a.digest,packages=a.lock['packages'],ui=sha(a.ui/'deployment.json'),
        visualReview='pending',shaderBranch='not measured',clothCache='not measured',
        driver=sha(Path(__file__)),state='running')
    write(a.out/'result.json',a.record)
def validate_log(a,log,moving):
    check(re.search(r'save loaded slot=\d+ scene=M01/1 leader=2\b',log),'wrong scene or leader')
    check(not re.search(r'first_runtime_failure=|locomotion rejected|actorfx reload rejected|fatal=',log),'runtime failure')
    rows=[dict(re.findall(r'(\w+)=([^\s]+)',l)) for l in log.splitlines() if 'locomotion pose slot=2 ' in l]
    if a.motion:
        links=44 if a.owner in (TRIPO,PEAR) else 0
        counts=re.findall(rf'locomotion bound slot=2 model={a.model} joints=(\d+) links=(\d+)\b',log)
        check('locomotion mounted owner='+MOTION in log and counts and
              all(int(k)==links and (not links or int(joints)==160) for joints,k in counts),
              'unexpected motion attachment count: '+str(counts[:4]))
        check(rows,'no motion pose')
        if moving:check(any(r['clip'] in ('2','3') and float(r['speed'])>0 for r in rows),'no locomotion movement samples')
        a.record['motion']=dict(samples=len(rows),clips=sorted({r['clip'] for r in rows}),links=links,
            surfaceSamples=sum(int(r['floor'])+int(r['visual']) for r in rows),
            stairsObserved=any(r['treads'] in ('1','true') for r in rows))
    else:check('locomotion mounted' not in log and not rows,'unexpected locomotion')
def pc_assets(a,root,battle):
    log=text(root/'logs/runtime.log')
    events=[json.loads(line) for line in text(root/'hits.jsonl').splitlines() if line.strip()] if (root/'hits.jsonl').exists() else []
    keys=set()
    for e in events:
        if e.get('event')!='actor.asset':continue
        k=e['key'];source=a.lock['resources'][k]
        check(e['lock']==a.digest and e['source']==source and e['digest']==a.lock['packages'][source]['digest'],'asset provenance mismatch '+k)
        keys.add(k)
    a.record['actorAssets']=sorted(keys)
    if a.owner:
        required={a.key,a.shadow,a.prefix+'c01.anm'}
        if battle:required.add(a.prefix+'z01.anm')
        check(required<=keys,'missing actor reads '+repr(required-keys))
    else:check(a.key not in keys,'unexpected signed actor read')
    validate_log(a,log,a.mode!='camera')
    check('desktop=3840x2160' in log and 'saved_display_restore=skipped' in log,'wrong PC display policy')
    err=text(root/'stderr.log')
    check(not re.search('actorfx (identity|material|deformation) rejected',err),'actor FX rejected')
def wardrobe_run(a,game,shot):
    sys.path.insert(0,str(TOOLS/'manager'))
    from manager import Manager
    from wardrobe import authorize,inspect,revoke
    manager=Manager(a.out/'manager',a.seal/'windows/pal4_mod.exe')
    packs=['aither.mengli_chanyou','aither.mengli_chanyou_nocape']
    index=read(a.dist/'index.json')['entries']
    pending=[]
    for name in packs:
        meta=index[name]
        manager.trust_package('local.port',name,meta['key'])
        pending.append(dict(id=name,author='local.port',path=a.dist/'packages'/(name+'.p4mod'),sha256=meta['digest']))
    manager.install_batch(pending)
    a.record['revisions']=[]
    def wait(label,marker):
        deadline=time.monotonic()+45
        while time.monotonic()<deadline:
            state=game.send('resume',frames=3)
            log=text(game.root/'logs/runtime.log')
            check('wardrobe fallback' not in log,'wardrobe fallback; inspect runtime.log')
            if marker in log:
                check(state['scene']['state']==1 and state['visual']['actor']['slot']==2,'lost leader while dressing')
                shot(label,state)
                return
            time.sleep(.12)
        raise RuntimeError('missing wardrobe draw: '+marker)
    for name in packs:
        verified=inspect(manager,name)
        keys=verified['resources']
        check(a.key in keys and all(k.startswith(a.prefix) and (k==a.key or k.endswith(('.png','.dds'))) for k in keys),'unexpected wardrobe scope')
        action=authorize(manager,a.profile,name,'106','body',keys)
        rev=action['revision']
        wait(name,'wardrobe submitted revision='+rev+' model=106 slot=2')
        grants=read(a.profile/'wardrobe/revisions'/rev/'grant.json')
        check(any(g['owner']==name and g['digest']==verified['digest'] and g['signer']==verified['signer']
                  and sorted(g['keys'])==keys for g in grants['grants']),'unauthenticated costume')
        hits=[r['key'] for r in map(json.loads,text(game.root/'hits.jsonl').splitlines())
              if r.get('event')=='wardrobe.asset' and r.get('revision')==rev]
        check(a.key in hits and set(hits)<=set(keys),'no matching wardrobe DFF')
        a.record['revisions'].append(dict(package=name,revision=rev,digest=verified['digest'],assets=sorted(set(hits))))
    revoke(a.profile)
    wait('restored','wardrobe restored revision='+rev)
    check(game.send('status')['lockSha256']==a.digest and game.epoch==1,'hot wardrobe changed host lock')
    game.verify_inputs()
    check('save loaded slot=0 scene=M01/1 leader=2' in text(game.root/'logs/runtime.log'),'wrong leader')
    a.record['wardrobeControl']='explicit manager grant on private copy; game panel not exercised'

def pc(a):
    a.record['sealed']=sealed(a.seal,'windows/pal4-windows-vulkan.exe','windows/pal4_combat_host.dll')
    # Do not use seal metadata's original (possibly overwritten) build path.
    deps=read(a.seal/'seal.json')['files']
    runtime=[key for key in deps if key.startswith('windows/') and key.endswith(('.spv','.dll'))]
    check(any(key.endswith('.spv') for key in runtime),'freeze with --windows-runtime')
    a.record['sealed'].update(sealed(a.seal,*runtime))
    exe=a.seal/'windows/pal4-windows-vulkan.exe'
    if a.mode=='camera':return sweep(a,exe)
    from player import Player
    from evidence import snapshot,settlement
    if a.case=='wardrobe':
        check(a.model=='106' and a.mode=='field' and a.dist,'wardrobe needs pc --case wardrobe --mode field --model 106 --dist DIR')
        a.profile=Path(shutil.copytree(a.profile,a.out/'runtime'))
    game=Player(a.out,exe,a.data,a.slot,inspection=a.case=='wardrobe')
    popen=subprocess.Popen
    def configure(argv,**kw):
        if str(argv[0])==str(exe):
            check('--hidden' in argv and kw['env']['PAL4_TEST_DISPLAY']=='1','non-isolated launch')
            argv=[*argv,'--rmlui-data',str(a.ui)]
            write(a.out/'launch.json',list(map(str,argv)))
        return popen(argv,**kw)
    frames={}
    def shot(label,state):
        info=snapshot(game,state,a.out/(label+'.png'))
        v=state['visual']
        frames[label]=dict(info,frame=state['frame'],scene=state['scene'],actor=v.get('actor'),camera=v.get('camera'))
        write(a.out/'frames.json',frames)
    try:
        with patch.object(subprocess,'Popen',configure):
            initial=game.start(dict(root=str(a.profile),digest=a.digest))
        a.record.update(pid=game.process.pid,display=game.check_display())
        shot('start',initial)
        start=frames['start']
        check(start['actor']['slot']==2 and start['scene']['state']==1,'slot 2 not leading')
        if a.case=='wardrobe':return wardrobe_run(a,game,shot)
        moved=0
        for t in (12,30,52,75,104):
            n=t-max(f['frame'] for f in frames.values())
            if n<=0:continue
            state=game.send('resume',frames=n)
            if state['scene']['state']!=1:break
            tag='walk-'+str(t)
            shot(tag,state)
            moved=max(moved,math.dist(start['actor']['position'],frames[tag]['actor']['position']))
        a.record['maxDistance']=moved
        check(moved>.2,'no movement on the real M01 route')
        if a.mode=='route':
            state=game.send('status')
            check(state['frame']<206,'missed battle checkpoint')
            pose=game.send('resume',frames=206-state['frame'])
            check(pose['frame']==206 and pose['scene']['state']==3,'battle frame drift')
            shot('battle',pose)
            token=uuid.uuid4().hex
            hit=game.send('replay',hits=1,runId=token)
            check(hit['runId']==token and hit['scene']['state']==3,'no attack')
            shot('attack',hit)
            hits=[v for v in map(json.loads,text(game.root/'hits.jsonl').splitlines()) if v.get('event')=='hit' and v.get('runId')==token]
            result=settlement(game.root,token,hits)
            check(any(1003 in (r['sourceRole'],r['targetRole']) for r in result),'Mengli missing in settlement')
            a.record['settlement']=result
        game.verify_inputs()
        pc_assets(a,game.root,a.mode=='route')
    finally:game.close()
def sweep(a,exe):
    from live import displays
    root=a.out/'camera';private=root/'private';logs=root/'logs'
    logs.mkdir(parents=True);(private/'save').mkdir(parents=True)
    shutil.copyfile(a.slot,private/'save/0.dat')
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('PAL4_','SDL_','VK_'))}
    env.update(__COMPAT_LAYER='HIGHDPIAWARE',PAL4_TEST_DISPLAY='1',PAL4_MOD_ROOT=str(a.profile),
        PAL4_MOD_LOG=str(root/'hits.jsonl'))
    cmd=[exe,'--hidden','--rmlui-data',a.ui,'--data',a.data,'--logs',logs,'--save-root',private,
        '--load-slot','0','--test-game-seed','1','--test-scene-camera-sweep','--test-seconds','125','--audio-backend','null']
    write(a.out/'launch.json',list(map(str,cmd)))
    write(a.out/'displays.json',displays())
    with (root/'stdout.log').open('wb') as out,(root/'stderr.log').open('wb') as err:
        subprocess.run(cmd,env=env,stdout=out,stderr=err,cwd=REPO,timeout=180,check=True)
    data=list(map(json.loads,text(logs/'test-scene-camera-sweep.jsonl').splitlines()))
    steps={v['step']:v for v in data}
    check(set(steps)==set(range(73)) and 'test scene camera sweep complete' in text(logs/'runtime.log'),'incomplete 72-step sweep')
    check(all(abs(math.remainder(steps[i]['yaw']-steps[i-1]['yaw'],360)-5)<.11 for i in range(1,73)),'unexpected yaw')
    a.record['cameraSweep']=dict(frames=len(data),steps=72,maxReversals=max(r['alternations'] for r in data))
    pc_assets(a,root,False)

def android(a):
    sys.path.insert(0,str(TOOLS/'combat'))
    from live import displays
    check(a.serial.startswith('emulator-') and a.avd,'only a named AVD, never a phone')
    check(a.case!='wardrobe','live wardrobe test requires the PC private manager')
    a.record['sealed']=sealed(a.seal,'android/base.apk')
    a.record['instrument']=sha(a.instrument_apk)
    harness=load('actor_android',TOOLS/'ports/android_game/replay.py')
    package=harness.PACKAGE
    check(package=='org.pal4.port.vkmods.library','only the dedicated emulator lab')
    output=a.out/'device'
    cmd=['replay.py','--adb',a.adb,'--serial',a.serial,'--avd',a.avd,'--seal',a.seal,
         '--ui',a.ui,'--data',a.data,'--fixture',a.profile,'--slot',a.slot,'--output',output,
         '--instrument-apk',a.instrument_apk,'--duration',str(510 if a.mode=='route' else 2)]
    if a.mode=='route':cmd+=['--route']
    if a.restart_lab:
        check(a.mode=='route','--restart-lab only for the pre-existing private route protocol')
        cmd+=['--restart-lab']
    write(a.out/'launch.json',list(map(str,cmd)))
    adb=harness.adb
    samples={}
    def running():
        foreground=adb('shell','dumpsys','activity','activities')
        check(any(('topResumedActivity=' in l or 'mResumedActivity:' in l) and
                  package+'/org.pal4.port.VulkanActivity' in l for l in foreground.splitlines()),'VulkanActivity not foreground; no input sent')
    def shot(label):
        from PIL import Image
        running()
        file=a.out/(label+'.png')
        file.write_bytes(adb('exec-out','screencap','-p',binary=True))
        with Image.open(file) as img:
            w,h=img.size
            check(w>h and img.convert('RGB').getbbox(),'not a landscape frame')
        return w,h
    def status(label,condition):
        deadline=time.monotonic()+105
        while time.monotonic()<deadline:
            try:
                r=json.loads(harness.remote_private('files/vulkan-logs/status.json'))
                if r.get('application_state_id')==1 and r.get('world')=='M01' and str(r.get('scene'))=='1' and condition(r):
                    samples[label]=r;write(a.out/'statuses.json',samples)
                    return r
            except (RuntimeError,json.JSONDecodeError,KeyError,TypeError):pass
            time.sleep(.5)
        raise RuntimeError('no matching Android status: '+label)
    def interact():
        deadline=time.monotonic()+110
        start=math.floor(float(started[0]))
        while time.monotonic()<deadline:
            try:
                last=json.loads(harness.remote_private('files/mods/last-session.json'))
                written=int(adb('shell','run-as',package,'stat','-c','%Y','files/vulkan-logs/status.json').strip())
                if last['lockSha256']==a.digest and last['timeMs']>=start*1000 and written>=start:break
            except (RuntimeError,json.JSONDecodeError,KeyError,ValueError):pass
            time.sleep(.8)
        else:raise RuntimeError('no fresh runtime evidence after launch')
        def ready(r):
            return (r.get('render_player_position') and r.get('render_camera',{}).get('at')
                    and r.get('script_state')=='finished' and not r.get('movie_playing'))
        # The field can report M01 before the entry overlay has released
        # touch capture. Keep the first reading and take exactly two gestures
        # after warmup, rather than injecting additional retries into a route.
        first=status('first-frame',ready)
        warmup=max(2.,min(30.,30./max(1.,float(first.get('fps',0)))))
        a.record['inputWarmupSeconds']=warmup
        time.sleep(warmup)
        before=status('idle',ready)
        w,h=shot('idle')
        def swipe(coords,ms):
            running()
            points=[round(s*v) for s,v in zip([w,h,w,h],coords)]
            a.record.setdefault('touch',[]).append(points+[ms])
            write(a.out/'inputs.json',a.record['touch'])
            adb('shell','input','swipe',*points,ms)
        axis=before['render_camera']['at']
        # A single short swipe can enter and leave the event queue between
        # consecutive renders. Keep the same endpoints; log actual duration,
        # measured fps and the resulting camera movement, even on failure.
        def duration(sample, minimum):
            fps=float(sample.get('fps',0))
            return max(minimum,min(6000,math.ceil(4500/max(1.,fps))))
        swipe((.79,.50,.92,.50),duration(before,560))
        turned=status('after-turn',lambda r:math.dist(axis,r['render_camera']['at'])>.012)
        shot('after-turn')
        a.record['directionChange']=math.dist(axis,turned['render_camera']['at'])
        if a.mode=='field':
            pos=turned['render_player_position']
            swipe((.17,.62,.17,.28),duration(turned,1080))
            moved=status('after-walk',lambda r:math.dist(pos,r['render_player_position'])>.2)
            a.record['distance']=math.dist(pos,moved['render_player_position'])
            shot('after-walk')
    started=[]
    def observe(*args,**kw):
        if args[:3]==('shell','am','start'):write(a.out/'launch-displays.json',displays())
        out=adb(*args,**kw)
        if args[:3]==('shell','date','+%s.%3N'):started.append(out.strip())
        if args[:3]==('shell','am','start') and a.mode!='route':
            check('Status: ok' in out and started,'not a fresh launch')
            interact()
        return out
    write(a.out/'displays.json',displays())
    with patch.object(harness,'adb',observe),patch.object(sys,'argv',list(map(str,cmd))):
        harness.main()
    receipt=read(output/'receipt.json')
    last=read(output/'last-session.json')
    check(receipt['lockSha256']==last['lockSha256']==a.digest and last['status']=='mounted','stale device owner')
    check(started and int(last['timeMs'])>=math.floor(float(started[0]))*1000,'stale last-session')
    check(receipt['sourceSlotSha256']==sha(a.slot),'emulator source mismatch')
    if a.owner:
        for key in (a.key,a.shadow):check(last['dffOwners'].get(key)==a.owner,'missing actual DFF '+key)
    else:check(a.key not in last['dffOwners'],'stock unexpectedly replaced')
    a.record.update(dffOwners=last['dffOwners'],receipt=receipt['run'])
    if a.mode!='route':
        check(samples and len(a.record['touch'])==(2 if a.mode=='field' else 1),'no current Android gestures')
    else:
        rows=[json.loads(l) for l in text(output/'combat-inputs.jsonl').splitlines()]
        check(any(any(p.get('record_id')==1003 for p in r.get('actors',[])) for r in rows),'Mengli not in combat')
        check(any(r.get('event')=='scene_after_combat' for r in rows),'no field return')
    validate_log(a,text(output/'runtime.log'),a.mode!='camera')

def compare(a):
    from PIL import Image, ImageChops, ImageStat
    fresh(a.out)
    docs=[read(p/'result.json') for p in (a.before,a.after)]
    check(all(d['command']=='pc' and d['state']=='observed' for d in docs),'expected two completed PC runs')
    for k in ('model','slot','sealed','ui','mode'):
        check(docs[0][k]==docs[1][k],'unequal '+k)
    check(docs[0]['lock']!=docs[1]['lock'],'not different profiles')
    frames=[read(p/'frames.json') for p in (a.before,a.after)]
    stats={}
    for name in sorted(set(frames[0]).intersection(frames[1])):
        l,r=[v[name] for v in frames]
        if any(l.get(k)!=r.get(k) for k in ('camera','frame','actor','scene','width','height')):continue
        imgs=[]
        for folder,meta in zip((a.before,a.after),(l,r)):
            image=folder/(name+'.png')
            check(sha(image)==meta['sha256'],'capture changed')
            imgs.append(Image.open(image).convert('RGB'))
        w,h=imgs[0].size
        diff=ImageChops.difference(*imgs)
        roi=diff.crop((w//4,h//5,w*3//4,h*9//10))
        stats[name]={'frame':l['frame'],'bbox':diff.getbbox(),'centerMeanAbs':ImageStat.Stat(roi).mean}
    write(a.out/'difference.json',{'sameCameraOnly':stats,'visuallyVerified':False})
    check(any(any(r['centerMeanAbs']) for r in stats.values()),'no different center pixels in aligned pairs')
    print('Captured same-camera pixel changes; visual QA still required',list(stats))
def main():
    p=argparse.ArgumentParser(description=__doc__)
    subs=p.add_subparsers(dest='command',required=True)
    for op in ('prepare','pc','android'):
        cmd=subs.add_parser(op)
        cmd.add_argument('--seal',type=Path,required=True)
        cmd.add_argument('--suite',type=Path,required=True)
        cmd.add_argument('--slots',type=Path,required=True)
        if op=='prepare':
            cmd.add_argument('--dist',type=Path,required=True)
            cmd.add_argument('--base',type=Path,required=True)
            cmd.add_argument('--cases',nargs='+',choices=CASES,default=['stock','motion','tripo','pear'])
            continue
        cmd.add_argument('--case',choices=CASES,required=True)
        cmd.add_argument('--model',choices=SOURCES,default='107')
        cmd.add_argument('--mode',choices=['field','camera','route'],default='field')
        cmd.add_argument('--data',type=Path,required=True)
        cmd.add_argument('--ui',type=Path,required=True)
        cmd.add_argument('--out',type=Path,required=True)
        if op=='pc':cmd.add_argument('--dist',type=Path,help='required only for --case wardrobe')
        if op=='android':
            cmd.add_argument('--adb',type=Path,required=True)
            cmd.add_argument('--instrument-apk',type=Path,required=True)
            cmd.add_argument('--serial',default='emulator-5596')
            cmd.add_argument('--avd',default='vklibrary')
            cmd.add_argument('--restart-lab',action='store_true')
    comp=subs.add_parser('compare')
    for f in ('before','after','out'):comp.add_argument('--'+f,type=Path,required=True)
    a=p.parse_args()
    for name,v in vars(a).items():
        if isinstance(v,Path):setattr(a,name,v.resolve())
    if a.command=='prepare':return prepare(a)
    if a.command=='compare':return compare(a)
    identity(a)
    try:
        (pc if a.command=='pc' else android)(a)
        check(sha(a.slot)==a.record['slot'],'private slot changed')
        a.record['state']='observed'
    except BaseException as e:
        a.record.update(state='incomplete',error=str(e)[:1500]);raise
    finally:
        write(a.out/'result.json',a.record)
    print('Run evidence:',a.out/'result.json','Visual review pending.')
if __name__=='__main__':main()
