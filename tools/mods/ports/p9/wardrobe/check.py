"""Verify a PC or Android-pulled wardrobe snapshot with the native host."""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--root',type=Path,required=True);p.add_argument('--host',type=Path,required=True);a=p.parse_args()
base=a.root.resolve(strict=True)/'wardrobe';active=json.loads((base/'active.json').read_text(encoding='utf8'));rev=active['revision']
if not isinstance(rev,str) or not re.fullmatch('[0-9a-f]{32}',rev):raise ValueError('No active revision')
root=base/'revisions'/rev;spec=json.loads((root/'grant.json').read_text(encoding='utf8'));trust=json.loads((root/'trust.json').read_text(encoding='utf8'))
if spec['schema']!=1:raise ValueError('Unsupported schema')
grants={g['owner']:g for g in spec['grants']};verified={}
if len(grants)!=len(spec['grants']):raise ValueError('Duplicate grant')
for owner,g in grants.items():
 archive=root/'library'/(owner+'.p4mod')
 if hashlib.sha256(archive.read_bytes()).hexdigest()!=g['digest'] or trust[owner]!=g['signer']:raise ValueError('Identity mismatch')
 reply=json.loads(subprocess.run([str(a.host),'inspect',str(archive),str(root/'trust.json')],capture_output=True,text=True,check=True).stdout)
 if not reply.get('ok') or reply['data']['digest']!=g['digest']:raise ValueError('Native signature failed')
 verified[owner]=reply['data']['resources']
keys=set()
for selection in spec['selections']:
 owner=selection['package'];g=grants[owner];key=selection['resource'];actor=selection['actor']
 if not key.startswith(f'actors/palactor/{actor}/') or key in keys or key not in g['keys'] or key not in verified[owner]:raise ValueError('Invalid selection')
 if selection['signer']!=g['signer'] or selection['digest']!=g['digest']:raise ValueError('Selection identity mismatch')
 keys.add(key)
print(json.dumps({'verified':True,'revision':rev,'packages':sorted(grants),'resources':sorted(keys),'runtimeOrVisualEvidence':False}))
