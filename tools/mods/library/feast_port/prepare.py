"""Export the verified local P8 feast as a signed-SDK author project; no network."""
import argparse,hashlib,json,math,re,shutil,struct,subprocess
from pathlib import Path
try:
 from .compare import compare,need,sha,local,read
except ImportError:
 from compare import compare,need,sha,local,read

ID='beifeng7p.dance_stage';OLD='local.feast';BASELINE='007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22'
P8_DIGEST='d2050c30bc9b7b77af6dad81230b69cf565b2647503a4b9e646843044b77eb5b'

def git(repo,*args):return subprocess.check_output(['git','-C',str(repo),*args])
def source(repo,revision,row):
 import p4mod
 need(not row.get('unverified') and re.fullmatch(r'[0-9a-f]{40}',revision) is not None,'unverified source or revision')
 diff=subprocess.run(['git','-C',str(repo),'diff','--quiet',BASELINE,revision,'--','source/content/beifeng7p.dance_stage'])
 need(diff.returncode==0,'author source changed since P8 baseline')
 name='feeds/'+ID+'/update.json';data=git(repo,'show',revision+':'+name);sig=git(repo,'show',revision+':'+name+'.sig')
 need(hashlib.sha256(data).hexdigest()==row['feedSha256'],'feed digest');p4mod.verify_signature(data,sig,row['sourceKey']);f=json.loads(data)
 need(f['id']==ID and f['version']==row['version'] and f['sha256']==row['sha256'] and f['public_key']==row['sourceKey'],'feed identity')
 return {k:row[k] for k in ('name','version','author','sha256','sourceKey','feed','feedSha256')}
def inspect(host,p8):
 f=p8/'library'/(OLD+'.p4mod');p=subprocess.run([str(host),'inspect',str(f),str(p8/'trust.json')],capture_output=True)
 try:j=json.loads(p.stdout)
 except ValueError:raise ValueError('invalid native host reply')
 need(p.returncode==0 and j.get('ok'),'P8 signature failed');v=j['data']
 need(v['id']==OLD and v['version']=='1.4.0' and v['digest']==P8_DIGEST and sha(f)==P8_DIGEST,'unexpected P8')
 return f

def members(archive):
 d=archive.read_bytes();need(len(d)>=76 and d[:8]==b'P4MOD1\r\n','bad P8');count=struct.unpack_from('<I',d,8)[0];need(0<count<=4096,'member count');p=12;files={}
 for _ in range(count):
  need(p+8<=len(d)-64,'truncated header');n,size=struct.unpack_from('<II',d,p);p+=8;need(n and n<=240 and p+n+size<=len(d)-64,'truncated payload')
  key=d[p:p+n].decode('ascii');p+=n;need(key not in files and re.fullmatch(r'[a-zA-Z0-9_./-]+',key) and all(x not in ('','.','..') for x in key.split('/')),'unsafe member');files[key]=d[p:p+size];p+=size
 need(p==len(d)-64,'archive tail');return files

def transform(files,origin,credits,oldCredits,*,version='1.4.7'):
 need(version in ('1.4.3','1.4.4','1.4.5','1.4.6','1.4.7'),'unknown feast conversion')
 manifest=json.loads(files['mod.json']);need(manifest['id']==OLD and manifest['version']=='1.4.0','P8 identity')
 resources={};creditKeys=[]
 for key,member in manifest['resources'].items():
  new=key.replace('/'+OLD+'/', '/'+ID+'/')
  if key.endswith('/'+OLD):new=key[:-len(OLD)]+ID
  need(new not in resources,'resource key collision')
  if key.startswith('notices/') and hashlib.sha256(files[member]).hexdigest()==oldCredits:creditKeys.append(new);member='content/'+hashlib.sha256(credits).hexdigest()+'.bin'
  resources[new]=member
 need(len(creditKeys)==1,'old credits not uniquely found')
 manifest.pop('functions',None);manifest.update(id=ID,version=version,resources=resources,author=origin['author'],name=origin['name'],
  origin={'id':ID,**origin,'kind':'registered-rw-release-not-vk-signature'},legacyPortVersion='1.4.0',legacyPortSourceVersion='1.2.9',legacyPortResourceSourceVersion='1.2.8')
 settings=manifest.setdefault('settings',{})
 need('music_volume' not in settings and 'strength' not in settings,'setting collision')
 settings['music_volume']={'type':'int','min':0,'max':100,'default':85,'live':True}
 settings['strength']={'type':'int','min':0,'max':140,'default':100,'live':True}
 caps=manifest.setdefault('requires',{}).setdefault('capabilities',[])
 for cap in ('vk.scene.audio_gain@1',):
  if cap not in caps:caps.append(cap)
 return manifest,creditKeys[0]

def upgrade_controls(code):
 # No media bytes touched: transform the signed P8 director source only.
 changes=[
  ("paid:0,tips:0,line:[],bag:[],picks:[],closing:false,busy:false,guestSeat:-1,retiring:[],ready:0});",
   "paid:0,tips:0,line:[],bag:[],picks:[],closing:false,busy:false,guestSeat:-1,retiring:[],ready:0,volume:Number(input.settings.music_volume),strength:Number(input.settings.strength)});"),
  ("send('scene.spawn',{actors,absolute:true,...plan});",
   "send('scene.spawn',{actors,absolute:true,...plan});if(performing){send('audio.gain',{percent:s.volume});send('actor.spring',{strength:s.strength});}"),
  ("}else if(k===14){s.eyes=!s.eyes;send('scene.patch',{actors:[{role:'viewer',hidden:!s.eyes},{role:'viewer3',hidden:s.eyes}]});camera();}",
   "    }else if(s.mode==='show' && (k===5||k===6||k===16||k===17)){\n        if(k===5||k===6){s.volume=Math.max(0,Math.min(100,s.volume+(k===5?-5:5)));send('settings.persist',{key:'music_volume',value:s.volume});send('audio.gain',{percent:s.volume});show('舞曲音量 '+s.volume+'%');}\n        else{s.strength=Math.max(0,Math.min(140,s.strength+(k===16?-5:5)));send('settings.persist',{key:'strength',value:s.strength});send('actor.spring',{strength:s.strength});show('摆动强度 '+s.strength+'%');}\n    }else if(k===14){s.eyes=!s.eyes;send('scene.patch',{actors:[{role:'viewer',hidden:!s.eyes},{role:'viewer3',hidden:s.eyes}]});camera();}"),
  ("button(0,s.paused?'继续':'暂停');button(1,'撒钱');button(2,s.closing?'确认停':'停曲');button(3,'账单');",
   "button(0,s.paused?'继续':'暂停');button(1,'撒钱');button(2,s.closing?'确认停':'停曲');button(3,'账单');button(5,'音量−');button(6,'音量+');button(16,'摆动−',7);button(17,'摆动+',8);")]
 for before,after in changes:
  need(code.count(before)==1,'director controls changed: '+before)
  code=code.replace(before,after)
 return code

def seated_anm(raw,nodes=133):
 """Translate only the root band of a verified standard RW clip (-1 to -1 * 36 bytes)."""
 need(len(raw)>=32 and 0<nodes<=4096,'invalid seated ANM')
 chunk,length,_,fmt,scheme,count,_,duration=struct.unpack_from('<7If',raw)
 need(chunk==27 and length==len(raw)-12 and fmt==256 and scheme==1 and
      nodes*2<=count<=2000000 and len(raw)==32+36*count and math.isfinite(duration) and duration>0,
      'invalid seated ANM extent')
 out=bytearray(raw)
 times=[];used=set()
 for i in range(count):
  offset=32+36*i
  time=struct.unpack_from('<f',raw,offset)[0]
  previous=struct.unpack_from('<i',raw,offset+32)[0]
  need(math.isfinite(time) and 0<=time<=duration,'invalid seated ANM time')
  if i<nodes:
   need(time==0 and previous in (-1,-36),'invalid seated ANM initial band')
   # librw HAnim reads int32 offset / 0x24. In C++, -1/36 is zero, not -1.
   if previous==-1:struct.pack_into('<i',out,offset+32,-36)
  else:
   parent=previous//36
   need(previous>=0 and previous%36==0 and parent<i and parent not in used and times[parent]<time,
        'invalid seated ANM predecessor')
   if i<2*nodes:need(parent==i-nodes,'invalid seated ANM second band')
   used.add(parent)
  times.append(time)
 return bytes(out)

def enhance(files,manifest,installed,spring_installer=None):
 # Original 1.2.9 separates first-person and third-person seated Tianhe.
 # The signed P8 implementation used only the generic actor. Both roles are
 # staged once and switched by visibility, without restarting the music.
 installedManifest=read(installed/'mod.json');signed={x['path'].lower():x for x in installedManifest['files']};extraBlocks={}
 for model in ('dfv','dtv'):
  root='gamedata/PALActor/'+model.upper()+'/'
  wanted=[root+model.upper()+'.dff']+[root+model.upper()+'_'+str(i)+'.png' for i in range(1,6)]+[root+x+'.anm' for x in ('C16','C19','C21')]
  for original in wanted:
   row=signed.get(original.lower());need(row is not None,'missing seated actor '+original)
   data=local(installed,row['path']).read_bytes();digest=hashlib.sha256(data).hexdigest();need(len(data)==row['size'] and digest==row['sha256'].lower(),'seated actor mismatch '+original)
   leaf=original.rsplit('/',1)[1].lower();logical='scene-assets/'+ID+'/'+model+'/'
   if manifest['version'] in ('1.4.4','1.4.5','1.4.6','1.4.7') and leaf in ('c19.anm','c21.anm'):data=seated_anm(data)
   if leaf.endswith('.dff'):logical+='model.dff'
   elif leaf.endswith('.png'):logical+='textures/'+leaf
   else:logical+='clips/'+leaf
   key='stream/'+logical;need(key not in manifest['resources'],'seated resource collision')
   hashes=[]
   for offset in range(0,len(data),4<<20):
    block=data[offset:offset+(4<<20)];h=hashlib.sha256(block).hexdigest();extraBlocks[h]=block;hashes.append(h)
   descriptor=json.dumps({'schema':1,'size':len(data),'chunkSize':4<<20,'chunks':hashes},separators=(',',':')).encode('ascii')
   member='content/'+hashlib.sha256(descriptor).hexdigest()+'.json';files[member]=descriptor;manifest['resources'][key]=member
 notice='gamedata/DanceNotices/nlohmann-json.txt';row=signed.get(notice.lower());need(row is not None,'missing 1.2.9 dependency notice')
 data=local(installed,row['path']).read_bytes();h=hashlib.sha256(data).hexdigest();need(len(data)==row['size'] and h==row['sha256'].lower(),'dependency notice mismatch')
 member='content/'+h+'.bin';files[member]=data;noticeKey='notices/feast/nlohmann-json';need(noticeKey not in manifest['resources'],'notice key collision');manifest['resources'][noticeKey]=member
 sceneKey='scene/banquet';old=manifest['resources'][sceneKey];scene=json.loads(files[old]);models=scene['interaction']['models'];preload=scene['interaction']['preload']
 for model in ('dfv','dtv'):
  need(model not in models and model not in preload,'seated model collision');models[model]=['c16','c19','c21'];preload[model]=['c16','c19','c21']
 if spring_installer is None:
  try: from .spring_profiles import install as spring_installer
  except ImportError: from spring_profiles import install as spring_installer
 spring_installer(scene,installed,signed)
 scene['interaction']['liveSettings']=['music_volume','strength']
 sceneBytes=json.dumps(scene,ensure_ascii=False,separators=(',',':')).encode('utf8');sceneMember='content/'+hashlib.sha256(sceneBytes).hexdigest()+'.json';files[sceneMember]=sceneBytes;manifest['resources'][sceneKey]=sceneMember
 entry=manifest['entry'];code=files[entry].decode('utf8')
 changes=[
  ("const actors:any[]=[role('viewer',venue.host,seat(),'c16')];", "const actors:any[]=[role('viewer','dfv',seat(),'c16'),role('viewer3','dtv',seat(),'c16')];"),
  ("send('scene.patch',{hide});", "send('scene.patch',{hide,actors:[{role:'viewer',hidden:!s.eyes},{role:'viewer3',hidden:s.eyes}]});"),
  ("}else if(k===14){s.eyes=!s.eyes;camera();}", "}else if(k===14){s.eyes=!s.eyes;send('scene.patch',{actors:[{role:'viewer',hidden:!s.eyes},{role:'viewer3',hidden:s.eyes}]});camera();}"),
  ("s.full=false;play('viewer','c19');attach(0,'viewer');", "s.full=false;play('viewer','c19');play('viewer3','c19');attach(0,s.eyes?'viewer':'viewer3');"),
  ("play('viewer','c21');", "play('viewer','c21');play('viewer3','c21');"),
  ("from:{role:'viewer',bone:staging.props[0].wrist}", "from:{role:s.eyes?'viewer':'viewer3',bone:staging.props[0].wrist}")]
 for before,after in changes:need(code.count(before)==1,'P8 director changed: '+before);code=code.replace(before,after)
 code=upgrade_controls(code)
 if manifest['version'] in ('1.4.5','1.4.6','1.4.7'):
  if __package__:from .seat_camera import revise
  else:from seat_camera import revise
  code=revise(code)
 if manifest['version'] in ('1.4.6','1.4.7'):
  if __package__:from . import salon,salon_director
  else:import salon,salon_director
  salon.install(files,manifest)
  code=salon_director.revise(code)
 if manifest['version']=='1.4.7':
  if __package__:from . import invitation
  else:import invitation
  code=invitation.revise(code)
 files[entry]=code.encode('utf8')
 return extraBlocks

def export(out,p8,host,repo,revision,registry,installed,releases,provenance,oldStore,upgradeProvenance):
 need(not out.exists(),'output exists');row=read(registry)['entries'][ID];origin=source(repo,revision,row)
 comparison=compare(installed,releases,provenance,registry,upgradeProvenance);credits=local(installed,'gamedata/DanceNotices/credits.txt').read_bytes()
 need(hashlib.sha256(credits).hexdigest()==comparison['newCreditsSha256'],'credits mismatch')
 archive=inspect(host,p8);files=members(archive);oldCredits=read(provenance)['stage']['members']['gamedata/DanceNotices/credits.txt']
 manifest,creditKey=transform(files,origin,credits,oldCredits);extraBlocks=enhance(files,manifest,installed);project=out/'projects'/ID;project.mkdir(parents=True);store=out/'store';store.mkdir()
 names=set(manifest['resources'].values());entry=manifest.get('entry')
 if entry:names.add(entry)
 for t in manifest.get('trials',[]):
  names.add(t['save']);
  if t.get('preview'):names.add(t['preview'])
 newCredit='content/'+hashlib.sha256(credits).hexdigest()+'.bin';written={}
 for name in names:
  data=credits if name==newCredit else files[name]
  if name.endswith(('.json','.ts')):need(b'local.feast' not in data,'legacy owner remains '+name)
  path=project/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data);written[name]=hashlib.sha256(data).hexdigest()
 blocks={}
 for key,member in manifest['resources'].items():
  if not key.startswith('stream/'):continue
  doc=json.loads((project/member).read_bytes());need(doc['schema']==1 and doc['size']>=0 and 65536<=doc['chunkSize']<=8<<20 and len(doc['chunks'])==(doc['size']+doc['chunkSize']-1)//doc['chunkSize'],'bad descriptor')
  remain=doc['size']
  for h in doc['chunks']:
   length=min(remain,doc['chunkSize']);need(re.fullmatch('[0-9a-f]{64}',h),'bad chunk name');dest=store/h
   if h in extraBlocks:
    data=extraBlocks[h];need(len(data)==length and hashlib.sha256(data).hexdigest()==h,'bad seated block')
    if not dest.exists():dest.write_bytes(data)
   else:
    src=local(oldStore,h);need(src.stat().st_size==length and sha(src)==h,'bad source block')
    if not dest.exists():shutil.copyfile(src,dest)
   need(dest.exists() and dest.stat().st_size==length and sha(dest)==h,'block copy mismatch')
   blocks[h]=length;remain-=length
  need(remain==0,'truncated stream')
 (project/'mod.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf8');written['mod.json']=sha(project/'mod.json')
 receipt={'schema':1,'source':origin,'sourceComparison':comparison,'p8Root':str(p8.resolve()),'oldStore':str(oldStore.resolve()),'repo':str(repo.resolve()),'revision':revision,'installed':str(installed.resolve()),'releases':str(releases.resolve()),'provenance':str(provenance.resolve()),'upgradeProvenance':str(upgradeProvenance.resolve()),'registry':str(registry.resolve()),'creditsKey':creditKey,'files':written,'blocks':blocks}
 (out/'receipt.json').write_text(json.dumps(receipt,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
 return {'files':len(written),'resources':len(manifest['resources']),'blocks':len(blocks),'blockBytes':sum(blocks.values()),'credits':creditKey}
if __name__=='__main__':
 p=argparse.ArgumentParser();
 for k in ('out','p8','host','repo','registry','installed','releases','provenance','old-store','upgrade-provenance'):p.add_argument('--'+k,type=Path,required=True)
 p.add_argument('--revision',required=True);a=p.parse_args();print(json.dumps(export(a.out,a.p8,a.host,a.repo,a.revision,a.registry,a.installed,a.releases,a.provenance,a.old_store,a.upgrade_provenance),ensure_ascii=False))
