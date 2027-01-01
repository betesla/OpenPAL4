"""Create one real signed, code-free wardrobe fixture from caller-owned DFF."""
import argparse,hashlib,json,re,struct,subprocess,sys,zlib
from pathlib import Path
MODS=Path(__file__).resolve().parents[3]
def main():
 p=argparse.ArgumentParser();
 for arg in ('dff','host','key','out'):p.add_argument('--'+arg,type=Path,required=True)
 p.add_argument('--actor',default='107');a=p.parse_args()
 if not re.fullmatch(r'[a-z0-9_-]{1,64}',a.actor):raise ValueError('Invalid actor')
 out=a.out.resolve();out.mkdir(parents=True,exist_ok=False);project=out/'project';content=project/'content';content.mkdir(parents=True)
 raw=a.dff.resolve(strict=True).read_bytes()
 if not 0<len(raw)<=32<<20:raise ValueError('DFF is empty or too large')
 packed=b'P4Z1'+struct.pack('<I',len(raw))+zlib.compress(raw,9);(content/'model.p4z').write_bytes(packed)
 resource=f'actors/palactor/{a.actor}/{a.actor}.dff';manifest={'format':1,'id':'p9.wardrobe_fixture','role':'extension','version':'1.0.0','hostApi':'^1.0.0','resources':{resource:'content/model.p4z'}}
 (project/'mod.json').write_text(json.dumps(manifest),encoding='utf8')
 archive=out/'p9.wardrobe_fixture.p4mod'
 done=subprocess.run([sys.executable,'-B',str(MODS/'build.py'),str(project),str(archive),'--host',str(a.host),'--key',str(a.key)],capture_output=True,text=True,check=True)
 build=json.loads(done.stdout)['data'];trust={'p9.wardrobe_fixture':build['publicKey']};(out/'trust.json').write_text(json.dumps(trust),encoding='utf8')
 cmd=[str(a.host),'inspect',str(archive),str(out/'trust.json')];result=subprocess.run(cmd,capture_output=True,text=True,check=True);info=json.loads(result.stdout)
 if not info.get('ok') or info['data']['digest']!=hashlib.sha256(archive.read_bytes()).hexdigest():raise ValueError('Native signature verification failed')
 receipt={'archive':str(archive),'id':manifest['id'],'resource':resource,'signer':build['publicKey'],'digest':info['data']['digest'],'sourceSha256':hashlib.sha256(raw).hexdigest(),'code':False}
 (out/'receipt.json').write_text(json.dumps(receipt,indent=2),encoding='utf8');print(json.dumps(receipt))
if __name__=='__main__':main()
