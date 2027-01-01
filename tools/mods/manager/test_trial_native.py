"""Run a signed trial extraction against the real host and a private test DAT."""
import base64, json, shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
import build
from trials import choices,prepare,preview

def run(host,base,key,seed,out):
    out.mkdir(parents=True,exist_ok=False);root=out/'root';lib=root/'library';lib.mkdir(parents=True)
    package='local.trialtest';raw=seed.read_bytes();manifest={'format':1,'id':package,'role':'extension','version':'1.0.0','hostApi':'^1.0.0','resources':{'ui/trialtest':'content/note.txt'},'trials':[{'id':'demo','name':'私有试验','save':'content/save.dat','preview':'content/preview.png'}]}
    project=out/'project';(project/'content').mkdir(parents=True)
    (project/'mod.json').write_bytes(build.encode(manifest));(project/'content/note.txt').write_bytes(b'test');(project/'content/save.dat').write_bytes(raw)
    image=base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+/aX0AAAAASUVORK5CYII=');(project/'content/preview.png').write_bytes(image)
    subprocess.run([sys.executable,'-B',str(Path(build.__file__)),str(project),str(lib/(package+'.p4mod')),'--key',str(key),'--host',str(host)],check=True,capture_output=True)
    shutil.copy2(base/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
    pub=build.sign('public',key).decode().strip();trust={'pal4.base':json.loads((base/'trust.json').read_text())['pal4.base'],package:pub}
    (root/'trust.json').write_text(json.dumps(trust));(root/'profile.json').write_text(json.dumps({'base':'pal4.base','enabled':[package]}))
    subprocess.run([str(host),'apply',str(lib),str(root/'trust.json'),str(root/'profile.json'),str(root/'lock.json')],check=True,capture_output=True)
    rows=choices(host,root);assert len(rows)==1 and rows[0]['id']=='demo'
    result=prepare(host,root,package,'demo',out/'branch');assert (out/'branch/save/0.dat').read_bytes()==raw
    assert preview(host,root,package,'demo',out/'preview.png').read_bytes()==image
    (out/'result.json').write_text(json.dumps(result,indent=2)+'\n');print('PASS signed list, extraction, byte equality, independent branch')
if __name__=='__main__':
 import argparse
 p=argparse.ArgumentParser()
 for key in ('host','base','key','seed','out'):p.add_argument('--'+key,type=Path,required=True)
 a=p.parse_args();run(a.host,a.base,a.key,a.seed,a.out)
