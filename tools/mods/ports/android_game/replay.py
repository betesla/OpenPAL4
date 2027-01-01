"""Private-emulator deployment and observation; never starts an emulator."""
import argparse,hashlib,json,re,subprocess,sys,tarfile,tempfile,time,uuid,zipfile
from pathlib import Path
PACKAGE='org.pal4.port.vkmods.library'
FOLDERS=['Common','cursor','Music','PALWorld','PALSound']
CPKS=['2d.cpk','database.cpk','Effect.cpk','MatFX.cpk','PALActor.cpk','palobject.cpk','palweapon.cpk','scenedata.cpk','script.cpk','ui.cpk','VideoA.cpk','videob.cpk']
def run(*args, binary=False, timeout=180):
 result=subprocess.run([str(x) for x in args],capture_output=True,timeout=timeout)
 if result.returncode:raise RuntimeError(f'command failed: {args[0]}: {result.stderr.decode(errors="replace")[-1000:]}')
 return result.stdout if binary else result.stdout.decode('utf8',errors='replace')
def adb(*args,binary=False,timeout=180):return run(A.adb,'-s',A.serial,*args,binary=binary,timeout=timeout)
def digest(path):
 h=hashlib.sha256()
 with path.open('rb') as f:
  for b in iter(lambda:f.read(1024*1024),b''):h.update(b)
 return h.hexdigest()
def stage_chunks(blocks,folder,stage,upload):
 # Avoid a process round trip for every cache hit. Only the manager decides
 # whether a cached object is authentic; it rehashes every referenced chunk.
 if not blocks:return
 if not re.fullmatch(r'files/replay-input/[0-9a-f]{32}',stage):raise ValueError('invalid staging area')
 listed=subprocess.run([str(A.adb),'-s',A.serial,'shell','run-as',PACKAGE,'ls','-1','files/mods/store'],
                       capture_output=True,timeout=60)
 known=set(listed.stdout.decode('ascii','replace').splitlines()) if not listed.returncode else set()
 pending=[]
 for key,size in blocks.items():
  if not re.fullmatch('[0-9a-f]{64}',key) or type(size) is not int or not 0<size<=(8<<20):
   raise ValueError('unsafe store descriptor')
  block=folder/key
  if block.is_symlink() or not block.is_file() or block.stat().st_size!=size or digest(block)!=key:
   raise ValueError('missing or corrupt chunk '+key)
  if key not in known:pending.append((block,size))
 # Only tar our own verified flat regular files. upload() hashes the private
 # copy before extraction; this never unpacks an archive supplied by a mod.
 with tempfile.TemporaryDirectory() as work:
  path=Path(work)/'blocks.tar'
  while pending:
   with tarfile.open(path,'w',format=tarfile.USTAR_FORMAT) as bundle:
    total=0
    while pending and total<32<<20:
     block,size=pending.pop()
     meta=tarfile.TarInfo(block.name)
     meta.size=size;meta.mode=0o600
     with block.open('rb') as src:bundle.addfile(meta,src)
     total+=size
   upload(path,path.name)
   transfer=stage+'/'+path.name
   adb('shell','run-as',PACKAGE,'tar','-xf',transfer,'-C',stage)
   adb('shell','run-as',PACKAGE,'rm',transfer)
 print('Staged',len(blocks),'blocks,',len(known.intersection(blocks)),'already cached',flush=True)

def remote_private(path):
 if not re.fullmatch(r'[a-zA-Z0-9_./-]+',path) or '..' in path.split('/'):raise ValueError('unsafe private path')
 exists=subprocess.run([str(A.adb),'-s',A.serial,'shell','run-as',PACKAGE,'test','-f',path],capture_output=True)
 if exists.returncode:raise RuntimeError('Missing device evidence '+path)
 return adb('exec-out','run-as',PACKAGE,'cat',path,binary=True)
def main():
 global A
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--adb',type=Path,required=True);p.add_argument('--serial',required=True);p.add_argument('--avd',required=True)
 p.add_argument('--data',type=Path,required=True);p.add_argument('--fixture',type=Path);p.add_argument('--slot',type=Path);p.add_argument('--prestage',action='store_true')
 p.add_argument('--instrument-apk',type=Path);p.add_argument('--output',type=Path,required=True)
 p.add_argument('--ui',type=Path,help='deployed PC UI directory (default: beside PC gamedata)')
 p.add_argument('--seal',type=Path,help='require this frozen APK on the emulator')
 p.add_argument("--trace-only",action="store_true",help="do not save intermediate BMPs on a private route")
 p.add_argument("--opening-stunt",nargs=2,type=int,metavar=("ACTOR","RECORD"))
 p.add_argument("--stunt-casts",type=int,choices=range(1,9),default=1)
 p.add_argument('--attack-pointer',action='store_true',help='Use deterministic attack-button taps on the private battle route')
 p.add_argument('--combat-seed',type=int,default=1)
 p.add_argument('--manager-only',action='store_true',help='prepare and check the signed manager profile without copying a save or launching the game')
 p.add_argument('--route',action='store_true',help='replay the same fixed-seed M01 encounter as desktop using private input files')
 p.add_argument('--restart-lab',action='store_true',help='restart only the marked, dedicated emulator application')
 p.add_argument('--duration',type=int,default=45);p.add_argument('--actions',type=Path,help='optional JSON touch actions in observed pixel coordinates')
 A=p.parse_args()
 if not re.fullmatch(r'emulator-[0-9]+',A.serial) or not re.fullmatch(r'[A-Za-z0-9_-]+',A.avd):raise ValueError('Dedicated emulator and AVD required')
 if not 1<=A.combat_seed<=65535 or (A.combat_seed!=1 and not A.route):raise ValueError('invalid private combat seed')
 if A.manager_only and (not A.seal or A.route or A.prestage or A.actions or A.slot):
  raise ValueError('Manager-only needs a sealed APK and no route, save or input actions')
 if A.route and (A.prestage or A.actions):raise ValueError('Route is a private standalone replay')
 if A.trace_only and not A.route:raise ValueError("trace only requires --route")
 if A.stunt_casts>1 and not A.opening_stunt:raise ValueError("cast count requires opening stunt")
 if A.opening_stunt and (not A.route or A.attack_pointer or not all(0<n<=65535 for n in A.opening_stunt)):
  raise ValueError("opening stunt requires a private route, positive IDs and no pointer strategy")
 if A.attack_pointer and not A.route:raise ValueError('Pointer policy requires private battle route')
 if not 1<=A.duration<=600:raise ValueError('duration out of range')
 avd=adb('emu','avd','name').splitlines()[0].strip()
 if avd!=A.avd:raise RuntimeError('Unexpected AVD: '+avd)
 if adb('shell','getprop','sys.boot_completed').strip()!='1':raise RuntimeError('Emulator not ready')
 packages=adb('shell','pm','list','packages','--user','0').splitlines()
 if 'package:'+PACKAGE not in packages:raise RuntimeError('Install dedicated P10 lab APK first')
 test=PACKAGE+'.replaysetup'
 installedApk=adb('shell','pm','path',PACKAGE).strip().removeprefix('package:')
 if not re.fullmatch(r'/data/app/[A-Za-z0-9_./=~-]+/base[.]apk',installedApk):
  raise RuntimeError('Expected a single isolated APK')
 apkHash=adb('shell','sha256sum',installedApk).split()[0]
 if A.seal:
  sealed=json.loads((A.seal/'seal.json').read_bytes())
  if sealed['files']['android/base.apk']['sha256']!=apkHash:raise RuntimeError('Emulator not running the sealed APK')
 adb('shell','run-as',PACKAGE,'id')
 external='/sdcard/Android/data/'+PACKAGE+'/files';root=external+'/PAL4';base=external+'/replay-input'
 marker=external+'/pal4-replay-marker.json'
 def exists(path):return subprocess.run([str(A.adb),'-s',A.serial,'shell','test','-e',path],capture_output=True).returncode==0
 installed=False
 def setup():
  nonlocal installed
  if installed:return
  installed=True
  if not A.instrument_apk:raise ValueError('Provide the dedicated --instrument-apk')
  adb('install','--no-incremental','-r','-t','--user','0',A.instrument_apk)
 if exists(marker):
  identity=json.loads(adb('exec-out','cat',marker,binary=True))
  if identity.get('schema')!=1 or identity.get('package')!=PACKAGE or identity.get('avd')!=avd:raise RuntimeError('Deployment marker mismatch')
  reuse=True
 else:
  if exists(root) or exists(base) or subprocess.run([str(A.adb),'-s',A.serial,'shell','run-as',PACKAGE,'test','-e','files/mods/repository.json'],capture_output=True).returncode==0:
   raise RuntimeError('Unmarked existing data; refuse to adopt it')
  reuse=False
 if not A.prestage and (not A.fixture or not A.instrument_apk or (not A.slot and not A.manager_only)):
  raise ValueError('Provide --fixture, --instrument-apk and (for gameplay) --slot')
 if A.manager_only and not reuse:raise ValueError('Manager requires an existing marked lab')
 if A.restart_lab:
  if not (reuse and A.seal and (A.route or A.manager_only)):raise ValueError('Restart requires a marked lab, sealed player and private route or manager')
  adb('shell','am','force-stop',PACKAGE)
 if not A.prestage and subprocess.run([str(A.adb),'-s',A.serial,'shell','pidof',PACKAGE],capture_output=True).returncode==0:
  raise RuntimeError('Game/launcher process active; close it before setup')
 actions=json.loads(A.actions.read_text(encoding='utf8')) if A.actions else []
 last=0.0
 for action in actions:
  if not isinstance(action,dict) or not isinstance(action.get('at'),(int,float)) or action['at']<last or action['at']>A.duration:raise ValueError('invalid action time')
  last=float(action['at']);kind=action.get('type');args=action.get('args')
  if kind not in ('tap','swipe','keyevent') or not isinstance(args,list) or not all(isinstance(x,int) and 0<=x<=10000 for x in args):raise ValueError('invalid input')
  if (kind=='tap' and len(args)!=2) or (kind=='swipe' and len(args)!=5) or (kind=='keyevent' and len(args)!=1):raise ValueError('invalid action shape')
 if A.output.exists():raise FileExistsError('Evidence output must be new')
 A.output.mkdir(parents=True)
 checks=[];total=0
 if not reuse:
  for name in CPKS:
   f=A.data/name
   if not f.is_file() or f.is_symlink():raise ValueError('Missing original CPK: '+name)
   total+=f.stat().st_size;checks.append({'path':name,'bytes':f.stat().st_size,'sha256':digest(f)})
  for name in FOLDERS:
   directory=A.data/name
   if not directory.is_dir() or directory.is_symlink():raise ValueError('Missing original directory: '+name)
   found=False
   for f in directory.rglob('*'):
    if f.is_symlink():raise ValueError('Symlink in original data')
    if f.is_file():total+=f.stat().st_size;found=True
   if not found:raise ValueError('Original resource directory is empty: '+name)
  free=adb('shell','df','-k','/sdcard').splitlines()[-1].split();available=int(free[3])*1024
  if available<total+512*1024*1024:raise RuntimeError('Insufficient emulator space')
  setup()
  early=adb('shell','am','instrument','-w','-e','run','provision',test+'/org.pal4.port.ReplaySetup')
  if 'PASS private directories prepared' not in early:raise RuntimeError(early)
  adb('shell','mkdir','-p',base)
  for name in CPKS:adb('push',A.data/name,root+'/gamedata/'+name,timeout=900)
  for name in FOLDERS:adb('push',A.data/name,root+'/gamedata/',timeout=1800)
  identity={'schema':1,'package':PACKAGE,'avd':avd,'deployment':uuid.uuid4().hex,'cpks':checks,'gamedataBytes':total}
  local=A.output/'deployment.json';local.write_text(json.dumps(identity),encoding='utf8');adb('push',local,marker)
 else:
  checks=identity['cpks'];total=identity['gamedataBytes']
  for item in checks:
   if digest(A.data/item['path'])!=item['sha256']:raise RuntimeError('Source differs from deployment marker')
 ui=A.ui or A.data.parent/'mods/openpal4/gamedatas/ui'
 if not (ui/'deployment.json').is_file():raise ValueError('Provide --ui pointing to the deployed PC UI')
 uiHash=digest(ui/'deployment.json')
 setup()
 if not exists(root+'/ui/rmlui'):
  target=A.output/'ui.zip'
  contents=json.loads((ui/'deployment.json').read_bytes())['members']
  if not all(k in contents for k in ('sprites.txt','layouts/MainWindow.rml','catalog.txt')):
   raise ValueError('Missing core UI')
  with zipfile.ZipFile(target,'x',zipfile.ZIP_DEFLATED,compresslevel=1) as package:
   package.write(ui/'deployment.json','deployment.json')
   for name,checksum in contents.items():
    file=ui/name
    if not file.resolve().is_relative_to(ui.resolve()) or file.is_symlink() or digest(file)!=checksum:
     raise ValueError('Invalid PC UI member '+name)
    package.write(file,name)
  name=uiHash+'.zip'
  adb('push',target,base+'/'+name)
  adb('shell','cat '+base+'/'+name+' | run-as '+PACKAGE+' tee files/'+name+' >/dev/null')
 uiResult=adb('shell','am','instrument','-w','-e','run','stageui','-e','hash',uiHash,test+'/org.pal4.port.ReplaySetup',timeout=420)
 if 'PASS verified UI '+uiHash not in uiResult:raise RuntimeError(uiResult)
 if A.prestage:
  (A.output/'receipt.json').write_text(json.dumps({'deployment':identity,'reused':reuse},indent=2),encoding='utf8')
  print(json.dumps({'prestaged':True,'reused':reuse}));return
 fixture=A.fixture.resolve(strict=True);trust=json.loads((fixture/'trust.json').read_text(encoding='utf8'));profile=json.loads((fixture/'profile.json').read_text(encoding='utf8'))
 if not trust or not profile.get('base') or not isinstance(profile.get('enabled'),list):raise ValueError('invalid signed fixture')
 if not A.manager_only and (not A.slot.is_file() or A.slot.is_symlink()):raise ValueError('A copied private slot is required')
 slot=0
 if not A.route and not A.manager_only:
  slot=next((i for i in range(100) if not exists(root+'/save/'+str(i)+'.dat')),None)
  if slot is None:raise RuntimeError('No unused private slot remains')
  adb('push',A.slot,root+'/save/'+str(slot)+'.dat')
 runid=uuid.uuid4().hex;stage='files/replay-input/'+runid
 adb('shell','run-as',PACKAGE,'mkdir','-p',stage)
 def upload(src,name):
  if not re.fullmatch(r'[a-z0-9_.-]+',name) or '..' in name:raise ValueError('Unsafe replay member')
  # Keep the binary hop on-device; adb shell on Windows may process
  # host stdin as text. Verify the copy before invoking the manager.
  temp=base+'/'+runid+'-'+name
  adb('push',src,temp)
  adb('shell','cat '+temp+' | run-as '+PACKAGE+' tee '+stage+'/'+name+' >/dev/null')
  actual=adb('shell','run-as',PACKAGE,'sha256sum',stage+'/'+name).split()[0]
  if actual!=digest(src):raise RuntimeError('Transfer mismatch: '+name)
  # Only retire the transfer file created for this unique run ID.
  adb('shell','rm',temp)
 if A.route:
  repo=Path(__file__).resolve().parents[4]
  upload(repo/'game/tests/routes/vk_story_fixtures/opening_inputs.txt','inputs.txt')
  upload(repo/'tools/mods/combat/m01-field.txt','waypoints.txt')
  upload(A.slot,'0.dat')
 blocks=json.loads((fixture/'blocks.json').read_bytes()) if (fixture/'blocks.json').is_file() else {}
 stage_chunks(blocks,fixture.parent/'store',stage,upload)
 for owner in trust:
  if not re.fullmatch(r'[a-z][a-z0-9._-]{0,95}',owner) or '..' in owner:raise ValueError('unsafe owner')
  if owner==profile['base']:continue
  archive=fixture/'library'/(owner+'.p4mod')
  if not archive.is_file() or archive.is_symlink():raise ValueError('missing fixture package '+owner)
  upload(archive,owner+'.p4mod')
 # A reinstall preserves the old manager repository. Same signer does not
 # mean the same API. Only accept the exact base pinned by the desktop plan.
 base_hash=json.loads((fixture/'profile.lock').read_bytes())['packages'][profile['base']]['digest']
 if not re.fullmatch('[0-9a-f]{64}',base_hash):raise ValueError('Invalid base digest')
 local=A.output/'fixture.json';local.write_text(json.dumps({'trust':trust,'profile':profile,'baseHash':base_hash,'route':A.route,'blocks':blocks,'consumeUploads':runid}),encoding='utf8');upload(local,'fixture.json')
 setup()
 receipt=adb('shell','am','instrument','-w','-e','run',runid,test+'/org.pal4.port.ReplaySetup',timeout=180)
 (A.output/'setup.txt').write_text(receipt,encoding='utf8')
 if 'PASS replay prepared lock=' not in receipt:raise RuntimeError('Manager setup failed; see setup.txt')
 lock=re.search(r'PASS replay prepared lock=([0-9a-f]{64})',receipt)
 if not lock:raise RuntimeError('Missing setup lock receipt')
 (A.output/'live-lock.json').write_bytes(remote_private('files/mods/live/lock.json'))
 (A.output/'profile.json').write_bytes(remote_private('files/mods/live/profile.json'))
 observed=json.loads((A.output/'live-lock.json').read_bytes())
 if observed!=json.loads((fixture/'profile.lock').read_bytes()):raise RuntimeError('Device produced a different lock')
 if A.manager_only:
  # Android JSON serializes paths differently. Native check reports the
  # canonical desktop lock digest; content equality was checked above.
  if lock[1]!=digest(fixture/'profile.lock'):raise RuntimeError('Manager lock receipt mismatch')
  details=dict(run=runid,apk=apkHash,lockSha256=lock[1],managerPrepared=True,gameplayVerified=False,guiVerified=False)
  (A.output/'receipt.json').write_text(json.dumps(details,indent=2),encoding='utf8')
  print(json.dumps(details));return
 args=['--es','parity_case','battle_route','--es','route_run',runid,'--ei','route_combat_seed',str(A.combat_seed)] if A.route else ['--ei','loadSlot',str(slot)]
 if A.trace_only:args+=["--ez","route_trace_only","true"]
 if A.opening_stunt:
  args+=['--ei','route_stunt_actor',str(A.opening_stunt[0]),'--ei','route_stunt_record',str(A.opening_stunt[1])]
  if A.stunt_casts>1:args+=['--ei','route_stunt_casts',str(A.stunt_casts)]
 if A.attack_pointer:args+=['--ez','route_pointer_attack','true']
 if sys.platform=='win32':
  sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'combat'))
  from live import displays
  modes=displays()
  (A.output/'test-display.json').write_text(json.dumps(next(d for d in modes if (d['width'],d['height'])==(3840,2160))),encoding='utf8')
 started_at=adb('shell','date','+%s.%3N').strip()
 replay='files/vk-routes/'+runid
 logs=replay+'/logs' if A.route else 'files/vulkan-logs'
 (A.output/'start.json').write_text(json.dumps(dict(run=runid,deviceTime=started_at,apk=apkHash,lock=lock[1])),encoding='utf8')
 launch=adb('shell','am','start','-W','-n',PACKAGE+'/org.pal4.port.VulkanActivity',*args)
 (A.output/'launch.txt').write_text(launch,encoding='utf8')
 if 'Error:' in launch:raise RuntimeError('Activity launch failed; see launch.txt')
 if 'Status: ok' not in launch:
  # A cold AVD may miss am start -W's deadline waiting for surfaceCreated.
  # Only a new route has unambiguous evidence that this exact launch ran.
  if not A.route or 'Status: timeout' not in launch:raise RuntimeError('Activity launch failed; see launch.txt')
  deadline=time.monotonic()+60
  while time.monotonic()<deadline:
   try:
    if remote_private(logs+'/combat-inputs.jsonl').strip():break
   except RuntimeError:pass
   time.sleep(1)
  else:raise RuntimeError('Activity start timed out without fresh route events')
 try:activity_pid=adb('shell','pidof','-s',PACKAGE).strip()
 except RuntimeError:activity_pid=''
 started=time.monotonic()
 for action in actions:
  delay=float(action['at'])-(time.monotonic()-started)
  if delay>0:time.sleep(delay)
  kind=action['type'];args=action['args']
  adb('shell','input',kind,*args)
 if A.route:
  next_pid_check=started+10
  while time.monotonic()-started<A.duration:
   time.sleep(2)
   if activity_pid.isdecimal() and time.monotonic()>=next_pid_check:
    next_pid_check=time.monotonic()+6
    try:current_pid=adb('shell','pidof','-s',PACKAGE).strip()
    except RuntimeError:current_pid=''
    # Collect the fresh route's final events immediately after a crash,
    # rather than waiting out a whole battle budget on a dead process.
    if current_pid!=activity_pid:
     (A.output/'route-exit.json').write_text(json.dumps(dict(start=activity_pid,after=current_pid)),encoding='utf8')
     break
   try:events=remote_private(logs+'/combat-inputs.jsonl')
   except RuntimeError:
    if time.monotonic()-started>8:
     crash=adb('logcat','-d','-t','250','-s','PAL4:E')
     if 'Vulkan startup failed:' in crash and PACKAGE+'/org.pal4.port.VulkanActivity' not in adb('shell','dumpsys','activity','activities'):
      (A.output/'startup-failure.txt').write_text(crash,encoding='utf8')
      break
    continue
   if b'runtime_exception' in events or b'fatal=' in events:break
   if time.monotonic()-started>6:
    try:failure=remote_private(logs+'/runtime.log')
    except RuntimeError:failure=b''
    if b'first_runtime_failure=' in failure:break
    if b'PALIV_COMBAT -> PALIV_GAME_OVER' in failure and b'end_sequence' in events:break
   if b'game_over' in events and b'end_sequence' in events:break
   if b'scene_after_combat' in events and b'scene_return' in events:
    time.sleep(2);break
 elif (remaining:=A.duration-(time.monotonic()-started))>0:time.sleep(remaining)
 (A.output/'screen.png').write_bytes(adb('exec-out','screencap','-p',binary=True))
 output_slot=remote_private(replay+'/save/0.dat') if A.route else adb('exec-out','cat',root+'/save/'+str(slot)+'.dat',binary=True)
 (A.output/'slot-after.dat').write_bytes(output_slot)
 (A.output/'activity.txt').write_text(adb('shell','dumpsys','activity','activities'),encoding='utf8')
 (A.output/'display.txt').write_text(adb('shell','wm','size')+adb('shell','wm','density'),encoding='utf8')
 (A.output/'logcat.txt').write_text(adb('logcat','-d','-v','threadtime',timeout=30),encoding='utf8')
 # The device may contain successful counters from older sessions. Never
 # accept another PID or a stale process log as proof of this render path.
 if activity_pid.isdecimal() and started_at.replace('.','',1).isdecimal():
  evidence=adb('logcat','-d','--pid='+activity_pid,'-T',started_at,'-v','epoch','-s','PAL4:I',timeout=30)
  (A.output/'render-process.log').write_text(evidence,encoding='utf8')
 collected=[]
 for remote,local in [('files/mods/last-session.json','last-session.json'),(logs+'/runtime.log','runtime.log'),(logs+'/status.json','status.json'),(logs+'/combat-inputs.jsonl','combat-inputs.jsonl')]:
  try:(A.output/local).write_bytes(remote_private(remote));collected.append(local)
  except RuntimeError:pass
 isolated=None
 if A.route and 'saveBranch' in observed and 'saveRouter' not in observed:
  branch=observed['saveBranch']
  if not re.fullmatch('[0-9a-f]{64}',branch):raise ValueError('Invalid branch digest')
  isolated=hashlib.sha256(remote_private(replay+'/.pal4-profiles/'+branch+'/save/0.dat')).hexdigest()
 details={'attackPointer':A.attack_pointer,'combatSeed':A.combat_seed,'branchSource':isolated,'apk':apkHash,'ui':uiHash,'route':A.route,'run':runid,'avd':avd,'serial':A.serial,'abi':adb('shell','getprop','ro.product.cpu.abilist').strip(),'gpu':adb('shell','dumpsys','SurfaceFlinger'),'lockSha256':lock.group(1),'slot':slot,'deployment':identity['deployment'],'sourceSlotSha256':digest(A.slot),'deviceSlotAfterSha256':hashlib.sha256(output_slot).hexdigest(),'sourceCpks':checks,'gamedataBytes':total,'collected':collected,'setup':'signed manager plan','gameplayVerified':False,'inputActions':len(actions)}
 if A.trace_only:
  contents=adb("shell","run-as",PACKAGE,"ls","-1",logs).splitlines()
  if "combat-inputs.jsonl" not in contents or any(name.startswith("combat-stage-") and name.endswith(".bmp") for name in contents):
   raise RuntimeError("trace mode was not honoured by the installed player")
  details["traceOnly"]=True
 if A.opening_stunt:details['openingStunt']=A.opening_stunt
 if A.stunt_casts>1:details['stuntCasts']=A.stunt_casts
 (A.output/'receipt.json').write_text(json.dumps(details,indent=2,ensure_ascii=False),encoding='utf8')
 if A.route:
  events=A.output/'combat-inputs.jsonl'
  if not events.is_file() or b'runtime_exception' in events.read_bytes() or b'scene_return' not in events.read_bytes():
   raise RuntimeError("No clean scene return; inspect the captured route evidence")
  if A.opening_stunt:
   trace=[json.loads(line) for line in events.read_bytes().splitlines()]
   if [[e["actor"],e["stunt"]] for e in trace if e.get("event")=="requested_stunt_confirm"]!=[A.opening_stunt]*A.stunt_casts:
    raise RuntimeError("Missing native stunt command")
  if A.attack_pointer:
   trace=[json.loads(line) for line in events.read_bytes().splitlines()]
   if not any(r.get("event")=="attack_pointer" for r in trace) or any(r.get("event")=="combat_healing_selector" for r in trace):
    raise RuntimeError("Pointer-only strategy was not executed")
 print(json.dumps({'output':str(A.output),'collected':collected,'gameplayVerified':False},ensure_ascii=False))
if __name__=='__main__':main()
