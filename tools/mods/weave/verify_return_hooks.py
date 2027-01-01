"""Host-only review of a newly generated SDK. Optional built test runner."""
import argparse,os,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('sdk',type=Path)
p.add_argument('--old',type=Path,required=True)
p.add_argument('--tests',type=Path)
args=p.parse_args()
def index(folder):
    return {r["id"]:r for r in json.loads((folder/'functions.json').read_bytes())['functions'] if not r.get("retired")}
old=index(args.old)
current=index(args.sdk)
for k,r in old.items():
    f=r.get("frame")
    if k not in current:raise ValueError('retired site: '+k)
    n=current[k]
    if any(name not in n["sites"] or n["sites"][name]!=binding for name,binding in r["sites"].items()):
        raise ValueError('changed v1: '+k)
    if not f:continue
    if not n.get("frame"):raise ValueError("removed frame: "+k)
    nf=n["frame"]
    if not {f['fingerprint'],*f.get('compatibleFingerprints',())}<={nf['fingerprint'],*nf.get('compatibleFingerprints',())}:
        raise ValueError('lost observer: '+k)
    if not set(f['phases'])<=set(nf['phases']):raise ValueError('lost phase: '+k)
    if f['phases'] in (['before'],['after']) and f!=nf:raise ValueError('lifetime changed: '+k)
targets={}
for policy in ('original-only','presence-or-empty'):
    selected=[r for r in current.values() if r.get('frame',{}).get('returnPolicy')==policy and 'windows' in r['platforms']]
    if not selected:raise ValueError('no witnessed Windows frame: '+policy)
    f=selected[0]['frame']
    print(policy,len(selected),'Windows; example',selected[0]['signature'],f['target'])
    targets[policy]=f['target']
if args.tests:
    env=dict(os.environ,PAL4_P15_FRAMES=json.dumps(targets))
    subprocess.run([args.tests.resolve()],env=env,check=True)
else:
    print('SDK comparison only; no executable tested')
