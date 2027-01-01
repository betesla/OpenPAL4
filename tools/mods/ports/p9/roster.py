"""Independent test-only roster profiles. No original MOD code used."""
from pathlib import Path as P
import sys,shutil,subprocess,json,os,hashlib,time,re
root,host,base,exe,data,save,lab=map(lambda s:P(s).resolve(),sys.argv[1:8])
case=sys.argv[8]
snapshotCase=case in ('snapshotTS','snapshotWasm','snapshotBad')
if snapshotCase:
    if not __debug__:raise RuntimeError("roster assertions must be enabled")
    sys.path.insert(0,str(P(__file__).resolve().parent.parent/'p10/battle'))
    import snapshot_probe
mods=P.cwd()/'tools/mods'
sys.path.insert(0,str(mods/'combat'))
from live import displays
def write(p,v):p.write_text(json.dumps(v,ensure_ascii=False,indent=2),encoding='utf8')
def read(p):return json.loads(p.read_bytes())
def sha(p):return hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
if "--dev" not in sys.argv:
    seal=read(host.parents[1]/'seal.json')['files']
    for f in (exe,exe.with_name('pal4_combat_host.dll'),host):
        assert seal['windows/'+f.name]['sha256']==sha(f)
    import zipfile
    with zipfile.ZipFile(host.parents[1]/'author/sdk.zip') as archive:
        for name in ('compile.cjs','build.py','capability_sdk.cjs','capability_hints.py','sign.cjs','wasm.py'):
            assert archive.read('tools/'+name)==(mods/name).read_bytes()
root.mkdir(exist_ok=True,parents=True)
lab.mkdir(exist_ok=True,parents=True)
key=root/'test-only.pem'
if not key.exists():subprocess.check_output(['node',mods/'sign.cjs','keygen',key])
folder=root/case
lib=folder/'library'
lib.mkdir(parents=True,exist_ok=True)
shutil.copyfile(base/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
trust={'pal4.base':read(base/'trust.json')['pal4.base']}
def add(project):
    owner=read(project/'mod.json')['id']
    options=[]
    if case=='snapshotWasm' and owner==snapshot_probe.OWNER:
        if '--clang' not in sys.argv:raise RuntimeError('snapshotWasm requires --clang PATH')
        options=['--clang',sys.argv[sys.argv.index('--clang')+1]]
    run=subprocess.run([sys.executable,'-B',mods/'build.py',project,lib/(owner+'.p4mod'),'--key',key,'--host',host,*options],capture_output=True)
    if run.returncode:raise RuntimeError(run.stdout[:500]+run.stderr[:500])
    trust[owner]=json.loads(run.stdout)['data']['publicKey']
def res(owner,resources):
    project=folder/(owner+"-source")
    project.mkdir(exist_ok=True)
    (project/"content").mkdir(exist_ok=True)
    files={}
    for i,(name,v) in enumerate(resources.items()):
        files[name]=f"content/item{i}.json"
        write(project/files[name],v)
    write(project/'mod.json',dict(format=1,role="extension",id=owner,version='1.0.0',hostApi='^1.0.0',resources=files))
    add(project)
bad=case in ('badid','badfive','limitOnly','unknown','duplicate','oversize')
counts={'classic':1,'three':3,'four':4,'five':5,'six':6,'logic':6,'manual':6,'cancel':6,'reject':6,
        'growth':3,'demo':1,'quick':6,'defeat':1,'nativeDemo':1,'extra':4,'duo':5,'noInput':1,'legacyA':4,'legacyB':3,'swap':6,'heal':6,'full':6}
if snapshotCase:counts[case]=6
if case not in counts and not bad:raise ValueError(case)
limit=counts.get(case,5)
tmp=list(range(1001,1001+min(limit,4)))
if case=='badid':limit=4;tmp[-1]=1005
if case=='badfive':tmp.append(1005)
if case in ('limitOnly','growth','full'):tmp=[]
if case=='oversize':limit=7
if case=='duplicate':limit=6
n=2 if case=='growth' else max(0,limit-4)
if case=='full':n=5
identities=['probe.caravan:rook','probe.medic:guide','probe.camp:guard','probe.hill:archer','probe.star:guest']
guests=identities[:n]
if case in ('badid','badfive','limitOnly'):guests=[]
if case=='duplicate':guests[1]=guests[0]
if case=='unknown':guests[0]='probe.absent:test'
if case not in ('classic','demo','nativeDemo','noInput'):
    line=dict(limit=limit,temporary_roles=tmp,enemy_hud=True)
    if guests:line.update(guests=guests)
    res('probe.lineup',{'combat/formation':line})
previews={'extra':1,'legacyA':1,'legacyB':2}
for i,keyid in enumerate(identities[:max(n,previews.get(case,0))]):
    owner,ident=keyid.split(':')
    unit=dict(id=ident,name=['访客甲','访客乙','访客丙','访客丁','访客戊'][i],model=['101','103'][i%2],hp=301+i,mp=30+i,
              attack=45+i,defense=29,speed=88+i*5)
    if case=='heal' and i==1:unit.update(hp=55,maxHp=302)
    res(owner,{'party/'+ident:dict(schema=1,characters=[unit],members=[ident])})
if snapshotCase:
    project=folder/'tactics'
    snapshot_probe.build(case,project,write)
    add(project)
if case in ('logic','manual','demo','nativeDemo','noInput','quick','cancel','reject','defeat','duo','swap','legacyA','legacyB'):
    project=folder/'rounds'
    shutil.copytree(mods/'battle/demo.sundial',project,dirs_exist_ok=True)
    config=project/'content/turns.json'
    doc=read(config)
    if case not in ('nativeDemo','noInput'):
        doc['automatic']=case not in ('manual','cancel')
        if case=='quick':doc.update(skip=True,rating=[3,12,50])
        if case=='duo':
            doc['skills'][0].update(link=dict(skill='wake',cost=2,window=0))
            doc.update(positions=[100,110,120,130,140,150],rating=[3,8,15])
        if case=='reject':doc['maxTurns']=1
        if case=='swap':
            doc.update(positions=[100,110,120,130,140,150],rating=[3,8,15])
            program=project/'src/main.ts'
            data_ts=program.read_text(encoding='utf8').replace('const hp =','if (((context >> 15) & 127) === 2) return 511; const hp =')
            program.write_text(data_ts,encoding='utf8')
        if case=='defeat':
            program=project/'src/main.ts'
            data_ts=program.read_text(encoding="utf8").replace("amount + 3","amount + 100000")
            program.write_text(data_ts,encoding="utf8")
        write(config,doc)
    add(project)
write(folder/'trust.json',trust)
write(folder/'profile.json',dict(base='pal4.base',enabled=list(trust)[1:],resources={'combat/formation':'probe.lineup'} if 'probe.lineup' in trust else {}))
if bad:
    write(folder/'previous.json',dict(base='pal4.base',enabled=[],resources={}))
    before=subprocess.run([host,'apply',lib,folder/'trust.json',folder/'previous.json',folder/'profile.lock'],capture_output=True,check=True)
    last=sha(folder/'profile.lock')
result=subprocess.run([host,'apply',lib,folder/'trust.json',folder/'profile.json',folder/'profile.lock'],capture_output=True)
(folder/'result.json').write_bytes(result.stdout)
if bad:
    assert result.returncode and b"formation.invalid" in result.stdout and b"probe.lineup" in result.stdout, result.stdout
    assert sha(folder/'profile.lock')==last
    print(case,"rejected, prior lock retained")
    sys.exit()
if result.returncode:
 print(case,'apply rejection',result.stdout[:420],result.stderr[:230]);sys.exit(3)
reply=read(folder/'result.json')['data']
write(folder/'apply.json',reply)
print(case,'accepted by apply',reply['lockSha256'],flush=True)
if snapshotCase:snapshot_probe.service(host,folder,case,read,write)
if '--package-only' in sys.argv:sys.exit()
out=lab/case
out.mkdir(exist_ok=False)
private=out/'private'
(private/'save').mkdir(parents=True)
shutil.copyfile(save,private/'save/0.dat')
logs=out/'logs'
logs.mkdir()
monitor=displays()
env={k:v for k,v in os.environ.items() if not k.upper().startswith(('PAL4_','VK_','SDL_'))}
env.update(__COMPAT_LAYER='HIGHDPIAWARE',PAL4_TEST_DISPLAY='1',PAL4_MOD_ROOT=str(folder),PAL4_MOD_LOG=str(out/'hits.jsonl'))
cmd=[exe,'--hidden','--data',data,'--logs',logs,'--save-root',private,'--load-slot',0,'--test-game-seed',1,'--route',P.cwd()/'game/tests/routes/vk_story_fixtures/opening_inputs.txt','--route-waypoints',mods/'combat/m01-field.txt','--test-route-camera-relative','--test-combat-inputs','--test-combat-seed',1,'--test-combat-normal','--test-combat-input-interval',3,'--audio-backend','null','--test-seconds',135]
if '--pointer' in sys.argv:cmd+=['--test-combat-pointer','--width',1280,'--height',720]
elif '--fast' in sys.argv:cmd+=['--width',800,'--height',450]
if '--fast' in sys.argv:cmd+=['--test-loaded-story',10600,'--test-story-speed-10x','--test-combat-speed-10x']
if case in ('manual','nativeDemo','noInput','cancel'):
    env['PAL4_TEST_BATTLE_INPUT']='cancel' if case=='cancel' else 'confirm'
if case=='noInput':
    env.pop('PAL4_TEST_BATTLE_INPUT',None)
    del cmd[cmd.index('--test-combat-inputs'):cmd.index('--audio-backend')]
    cmd[-1]=36
cmd=list(map(str,cmd))
write(out/'launch.json',cmd)
with (out/'stdout.log').open('wb') as a,(out/'stderr.log').open('wb') as b:
 p=subprocess.Popen(cmd,env=env,stdout=a,stderr=b)
 try:code=p.wait(210)
 except subprocess.TimeoutExpired:p.terminate();p.wait(15);code='timeout'
trace=(logs/'runtime.log').read_text('utf8','replace')
display=next((s for s in trace.splitlines() if 'test_display ' in s),'')
assert 'desktop=3840x2160' in display and 'saved_display_restore=skipped' in display
emitted=[s[:208] for s in trace.splitlines() if any(k in s for k in ('battle.framework','layer formation','combat skill seed=', 'formation requires','fatal=','party/','party action','party mounted','state exchange PALIV_COMBAT','mods disabled','MOD activation','layer rejected'))]
events=logs/'combat-inputs.jsonl'
rows=[json.loads(s) for s in events.read_text('utf8','replace').splitlines() if s.strip()] if events.exists() else []
native=sorted({a['record_id'] for r in rows for a in r.get('actors',[]) if a['player']})
exitRows=[r.get('result') for r in rows if r.get('event')=='end_sequence']
assert sha(save)==sha(private/'save/0.dat')
result=dict(case=case,exit=code,native=native,decisions=emitted,outcomes=exitRows,sceneReturn=any(r.get('observation')=='scene_return' for r in rows),slot=sha(save),exe=sha(exe),display=display,monitors=monitor,lock=reply['lockSha256'])
result["control"]=sorted({a['record_id'] for r in rows for a in r.get('actors',[]) if a['player'] and r.get('control_actor')==a['actor']})
result["stage"]=max((sum(1 for a in r.get('actors',[]) if a['player'] and a['animation']) for r in rows),default=0)
result["clicked"]=sorted({r['control_actor'] for r in rows if r.get('event')=='combat_camera_before_attack_pointer'})
result["turns"]={str(a["record_id"]):a["turn_count"] for r in rows for a in r.get("actors",[]) if a["player"]}
write(out/'receipt.json',result)
print(code,native,emitted[:9],emitted[-2:],exitRows,result['sceneReturn'])


if snapshotCase:snapshot_probe.verify(trace,case)
assert code==(5 if case=='defeat' else 0) and 'fatal=' not in trace,case
if case!='noInput':
    assert len(native)==counts[case] and result['stage']==len(native), result
    if case=='defeat':
        assert trace.count('battle.framework commit')==1 and 'rating=0 result=2' in trace
        assert exitRows==[0] and rows[-1]['observation']=='game_over' and 'PALIV_COMBAT -> PALIV_GAME_OVER' in trace
    else:assert result['sceneReturn'] and exitRows==[1],result
else:assert 'battle.framework open' in trace and 'battle.framework rollback' not in trace
if case not in ('noInput','defeat'):
    scene=next(r for r in rows if r.get('event')=='scene_after_combat')
    assert [p['role'] for p in scene['players']]==[1001]
    if case in ('classic','growth','full'):
        assert (scene['players'][0]['experience'],scene['money'])==(120,80)
    if tmp and 'probe.lineup' in trust:
        assert (scene['players'][0]['experience'],scene['money'])==(90,60)
if case in ('five','six','growth','full'):
    assert native[-1] in result['control'] and result['turns'][str(native[-1])]>0,result
    if '--pointer' in sys.argv:assert any(a['record_id']==native[-1] and a['actor'] in result['clicked'] for r in rows for a in r.get('actors',[])),result
if case in ('manual','logic','nativeDemo','duo','quick','demo','legacyA','legacyB','swap'):
    assert trace.count('battle.framework commit')==1 and 'battle.framework rollback' not in trace
if case=='cancel':assert 'battle.framework cancel' in trace and 'battle.framework commit' not in trace
if case=='reject':assert 'battle.framework rollback' in trace and 'battle.framework commit' not in trace
if case=='heal':
    healed=next(r for r in rows if r.get("event")=="confirm_heal_target")
    assert healed["hp"]==55 and healed["max_hp"]==302
    assert any(a["record_id"]==native[-1] and a["actor"]==healed["actor"] and a["hp"]>55
               for r in rows for a in r.get("actors",[]))
if case=='duo':assert ' link.wake ' in trace
if case=='swap':assert ' swap ' in trace
if case in ('legacyA','legacyB','manual','logic'):
    assert 'players='+str(limit)+' guests='+str(max(n,previews.get(case,0))) in trace
if case in ('logic','manual','quick','reject','cancel'):
    assert 'battle.framework open' in trace
