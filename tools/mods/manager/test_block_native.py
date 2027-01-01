"""Use a real signed package/host with local simulated block transport."""
import hashlib,json,subprocess,sys
from pathlib import Path
from manager import Manager
from block_distribution import repair

def run(host,key,out):
 out.mkdir(parents=True,exist_ok=False);proj=out/'project';(proj/'content').mkdir(parents=True)
 data=b'portable-block-fixture-'*4096;digest=hashlib.sha256(data).hexdigest()
 descriptor={'schema':1,'size':len(data),'chunkSize':131072,'chunks':[digest]}
 (proj/'content/chunk.json').write_text(json.dumps(descriptor))
 (proj/'mod.json').write_text(json.dumps({'format':1,'id':'local.blocktest','role':'extension','version':'1.0.0','hostApi':'^1.0.0','resources':{'stream/media/probe.bin':'content/chunk.json'}}))
 archive=out/'local.blocktest.p4mod';tools=Path(__file__).parents[1]
 subprocess.run([sys.executable,'-B',str(tools/'build.py'),str(proj),str(archive),'--key',str(key),'--host',str(host)],check=True,capture_output=True)
 pub=subprocess.check_output(['node',str(tools/'sign.cjs'),'public',str(key)],text=True).strip()
 m=Manager(out/'manager',host);m.trust_author('local','local.',pub)
 index={'format':1,'package':'local.blocktest','digest':hashlib.sha256(archive.read_bytes()).hexdigest(),'blocks':{digest:{'size':len(data),'url':'https://example.invalid/'+digest}}}
 raw=json.dumps(index).encode();sig=subprocess.check_output(['node',str(tools/'sign.cjs'),'sign',str(key)],input=raw)
 attempts=[]
 def transport(task,url,expected,size,**kwargs):
  attempts.append(url);p=m.root/'downloads'/(expected+'.part');p.write_bytes(data);return p
 m.download_task=transport
 repair(m,'local',archive,raw,sig);dest=m._blocks.path/digest;assert dest.read_bytes()==data
 repair(m,'local',archive,raw,sig);assert len(attempts)==1
 dest.write_bytes(b'x'*len(data));repair(m,'local',archive,raw,sig);assert dest.read_bytes()==data and len(attempts)==2
 (out/'result.json').write_text(json.dumps({'nativeHost':str(host),'package':index['digest'],'block':digest,'repair':True,'transport':'simulated local'},indent=2)+'\n')
 print('PASS signed index, native descriptor match, reuse and corruption repair (simulated transport)')
if __name__=='__main__':
 import argparse
 p=argparse.ArgumentParser();p.add_argument('--host',type=Path,required=True);p.add_argument('--key',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();run(a.host,a.key,a.out)
