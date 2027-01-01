"""Export two verified P8 works into editable SDK projects; no game or network."""
import argparse,hashlib,json,re,struct,subprocess
from pathlib import Path
try:
 from . import dream
 from .battle import upgrade_battle
 from .observer import upgrade_observer
 from .dialogue import upgrade_dialogue
except ImportError:
 import dream
 from battle import upgrade_battle
 from observer import upgrade_observer
 from dialogue import upgrade_dialogue

IDS=('beifeng7p.dream_trial','beifeng7p.first_person')
BASELINE='007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22'
P8={'beifeng7p.dream_trial':('0.2.0','6ad8fb404bac2abf58f2c9cbd1539c665fe746af4cb18dea0e9aac114a28cf3d','0.2.2'),
    'beifeng7p.first_person':('0.5.0','30c99b844546a66ce48a6d16f5e6ccf1c3e006b36793b0d752fcb106b6b07b0b','0.5.3')}

def require(ok,msg):
 if not ok:raise ValueError(msg)
def sha(data):return hashlib.sha256(data).hexdigest()
def git(repo,*args):return subprocess.check_output(['git','-C',str(repo),*args])
def save(path,obj):path.write_text(json.dumps(obj,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
def inspect(host,archive,trust):
 p=subprocess.run([str(host),'inspect',str(archive),str(trust)],capture_output=True)
 try:j=json.loads(p.stdout)
 except ValueError:raise ValueError('host inspect invalid JSON')
 require(p.returncode==0 and j.get('ok'),'P8 signature rejected');return j['data']
def members(path):
 data=path.read_bytes();require(len(data)>=76 and data[:8]==b'P4MOD1\r\n','bad P8 archive');count=struct.unpack_from('<I',data,8)[0];require(0<count<=4096,'member count');pos=12;out={}
 for _ in range(count):
  require(pos+8<=len(data)-64,'truncated header');n,size=struct.unpack_from('<II',data,pos);pos+=8
  require(n and n<=240 and pos+n+size<=len(data)-64,'truncated file');name=data[pos:pos+n].decode('ascii');pos+=n
  require(name not in out and re.fullmatch(r'[a-zA-Z0-9_./-]+',name) and all(x not in ('','.','..') for x in name.split('/')),'unsafe member');out[name]=data[pos:pos+size];pos+=size
 require(pos==len(data)-64,'archive tail');return out

def transform_trial(manifest,files,repo,revision):
 converted=dream.upgrade(manifest,files)
 prefix=revision+':source/content/'+IDS[0]+'/'
 def source(name):return git(repo,'show',prefix+name+'.cs.inc').decode('utf8')
 node=json.loads(converted[manifest['resources'][dream.TRIAL]])
 dream.compare_author(node,source('briefing'),source('scene_entry'))
 return converted

def transform_director(code):
 code=code.replace("\r\n","\n").replace("\r","\n")
 needle="const defaultInset:boolean=true;"
 require(code.count(needle)==1,"unexpected P8 camera source")
 code=code.replace(needle,"const defaultInset:boolean=false;")
 return upgrade_observer(upgrade_dialogue(upgrade_battle(code)))

def verify_sources(repo,revision,rows):
 import p4mod
 changes=subprocess.run(['git','-C',str(repo),'diff','--quiet',BASELINE,revision,'--','source/content/beifeng7p.dream_trial','source/native/beifeng7p.first_person'])
 require(changes.returncode==0,'author source changed since audited P8 revision')
 evidence={}
 for id in IDS:
  row=rows[id];require(not row.get('unverified'),'unverified author record '+id);path='feeds/'+id+'/update.json';feed=git(repo,'show',revision+':'+path);signature=git(repo,'show',revision+':'+path+'.sig')
  require(sha(feed)==row['feedSha256'],'signed feed mismatch '+id);p4mod.verify_signature(feed,signature,row['sourceKey']);f=json.loads(feed)
  require(f['id']==id and f['version']==row['version'] and f['sha256']==row['sha256'] and f['public_key']==row['sourceKey'],'feed identity mismatch '+id)
  evidence[id]={k:row[k] for k in ('name','version','author','sha256','sourceKey','feed','feedSha256')}
 return evidence

def export(out,p8,host,repo,revision,registry):
 require(not out.exists(),'output already exists');rows=json.loads(registry.read_text(encoding='utf8'))['entries'];orig=verify_sources(repo,revision,rows)
 archived={}
 for id in IDS:
  f=p8/'library'/(id+'.p4mod');data=inspect(host,f,p8/'trust.json');version,digest,_=P8[id]
  require(data['id']==id and data['version']==version and data['digest']==digest and sha(f.read_bytes())==digest,'unexpected signed P8 '+id)
  archived[id]=members(f)
 out.mkdir(parents=True);(out/'projects').mkdir();report={'schema':1,'source':orig,'p8Root':str(p8.resolve()),'repo':str(repo.resolve()),'revision':revision,'projects':{}}
 for id in IDS:
  files=archived[id];m=json.loads(files['mod.json']);p=out/'projects'/id;p.mkdir()
  if id==IDS[0]:files.update(transform_trial(m,files,repo,revision))
  names=set(m['resources'].values())
  for trial in m.get('trials',[]):
   names.add(trial['save'])
   if trial.get('preview'):names.add(trial['preview'])
  if m.get('entry'):names.add(m['entry'])
  for name in names:
   require(name in files and re.fullmatch(r'[a-zA-Z0-9_./-]+',name) and all(x not in ('','.','..') for x in name.split('/')),'missing project member')
   dest=p/name;dest.parent.mkdir(parents=True,exist_ok=True);dest.write_bytes(files[name])
  if id==IDS[1]:
   source=p/m['entry'];code=source.read_text(encoding='utf8');source.write_bytes(transform_director(code).encode('utf8'))
  m.pop('functions',None);m['version']=P8[id][2];m['author']=rows[id]['author'];m['name']=rows[id]['name'];m['origin']={'id':id,**orig[id],'kind':'registered-rw-release-not-vk-signature'};m['legacyPortVersion']=P8[id][0];m['legacyPortSourceVersion']=rows[id]['version'];save(p/'mod.json',m)
  report['projects'][id]={x.relative_to(p).as_posix():sha(x.read_bytes()) for x in p.rglob('*') if x.is_file()}
 save(out/'receipt.json',report);return {id:len(report['projects'][id]) for id in IDS}
if __name__=='__main__':
 p=argparse.ArgumentParser();
 for k in ('out','p8','host','repo','registry'):p.add_argument('--'+k,type=Path,required=True)
 p.add_argument('--revision',required=True);a=p.parse_args();print(json.dumps(export(a.out,a.p8,a.host,a.repo,a.revision,a.registry),ensure_ascii=False))
