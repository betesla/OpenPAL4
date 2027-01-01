"""Offline control-flow checks for the exported SDK project; not gameplay."""
import argparse,json,sys
try:
 from .dream import check_paths
except ImportError:
 from dream import check_paths
from pathlib import Path

def run(project,p8_tools):
 sys.path.insert(0,str(p8_tools));from check import walk
 def require(ok,msg):
  if not ok:raise ValueError(msg)
 m=json.loads((project/'mod.json').read_bytes());require(m['id']=='beifeng7p.dream_trial' and m['version']=='0.2.2','identity')
 res=m['resources'];node=json.loads((project/res['story/nodes/trial']).read_bytes());finish=json.loads((project/res['story/nodes/fortune']).read_bytes())
 require(all(x['match']=='unique' for x in (node['anchor'],node['resumeAt'],finish['anchor'])),'anchors')
 battle,=[x for x in node['steps'] if x['op']=='battle']
 require(battle['participants']==[1001] and battle['initialVitals']=={'hp':'full','mp':'full'} and battle['settlement']=={'ticket':'dream_guardian','experience':3600},'battle')
 require(finish['afterNode']=='trial' and finish['steps'][0]['args']==['M10','10','',True] and finish['when']==[{'global':0,'cmp':'eq','value':61003}],'handoff')
 voices=[x['voice'] for x in node['steps'] if x['op']=='dialogue'];require(len(voices)==len(set(voices))==62,'voices')
 for voice in voices:require((project/res['vfs/palsound/'+voice+'.mp3']).stat().st_size>1024,'voice member')
 cases=check_paths(node,walk)
 return {'ok':True,'cases':cases,'voices':len(voices),'scope':'static graph, not actual combat'}
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--project',type=Path,required=True);p.add_argument('--p8-tools',type=Path,required=True);a=p.parse_args();print(json.dumps(run(a.project,a.p8_tools),ensure_ascii=False))
