"""Compare published pure validation and the shipped VK script. No networking."""
from pathlib import Path
import json,sys,hashlib,zipfile,subprocess,argparse,tempfile
def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("release",type=Path)
    parser.add_argument("--project",type=Path)
    args=parser.parse_args()
    mods=Path('tools/mods')
    sys.path[:0]=[str(mods/'library'),str(mods/'ports')]
    from upstream import verify
    from parallel import project,vectors
    path=args.project or (mods/'library/beifeng7p.parallel')
    m=json.loads((path/'mod.json').read_bytes())
    src=json.loads((mods/'library/sources.json').read_bytes())['entries'][m['id']]
    if hashlib.sha256(args.release.read_bytes()).hexdigest()!=src['sha256']:raise ValueError('release drift')
    with zipfile.ZipFile(args.release) as z:
        raw=z.read('mod.json')
        verify(raw,z.read('mod.sig'),src['sourceKey'])
        original=json.loads(raw)
        if any(original[k]!=m[k] for k in ('id','version','author','conflicts')):raise ValueError('author drift')
    with tempfile.TemporaryDirectory() as d:
        ref=project(Path(d),args.release)
    # Evaluate ONLY the pinned pure validators and the signed-project TS.
    tests=list(vectors())
    script="""
const ts=require('typescript'),fs=require('fs');
const {src,ref,tests}=JSON.parse(fs.readFileSync(0,'utf8'));
const fn=new Function(ts.transpile(src,{target:ts.ScriptTarget.ES2020})+';return policy;')();
const orig=new Function(ref+';return q=>({capacity:validCapacity(q.capacity),chat:validChat(q.text),members:readPeers(q.peers,q.self,q.capacity)?.map(display)??null});')();
for(const q of tests) require('node:assert/strict').deepEqual(fn(q),orig(q));
console.log(tests.length+' pinned protocol checks passed');
"""
    subprocess.run(['node','-e',script],input=json.dumps(dict(src=(path/'src/main.ts').read_text('utf8'),ref=ref,tests=tests)).encode(),check=True)
if __name__=='__main__':main()
