"""Build the author's exact 0.1.32 outfit for VK without mutating source or keys."""
import argparse, json, subprocess, sys, tempfile
from pathlib import Path

MODS=Path(__file__).resolve().parents[3]
def main():
    p=argparse.ArgumentParser()
    for key in ('source','out','key','host','base'):p.add_argument('--'+key,type=Path,required=True)
    a=p.parse_args();source=a.source.resolve(strict=True);out=a.out.resolve();out.parent.mkdir(parents=True,exist_ok=True)
    if out.exists():raise FileExistsError('Output must be new')
    pub=subprocess.check_output(['node',str(MODS/'sign.cjs'),'public',str(a.key.resolve(strict=True))],text=True).strip()
    with tempfile.TemporaryDirectory(dir=out.parent,prefix='outfit-work-') as tmp:
        project=Path(tmp)/'projects'
        subprocess.run([sys.executable,'-B',str(MODS/'ports/outfit/convert.py'),'--source',str(source),'--output',str(project)],check=True)
        args=[sys.executable,'-B',str(MODS/'compact.py'),'--package','local.lm107_compact','--host',str(a.host),'--base',str(a.base),'--key',str(a.key),'--public',pub,'--out',str(out)]
        args += [str(project/m) for m in ('106','107','106j15','106j16_j17')]
        subprocess.run(args,check=True)
    print(json.dumps({'root':str(out),'package':str(out/'library/local.lm107_compact.p4mod'),'trust':str(out/'trust.json'),'public':pub},ensure_ascii=False))
if __name__=='__main__':main()
