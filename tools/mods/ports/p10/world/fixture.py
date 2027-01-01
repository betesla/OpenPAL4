"""Build a locally signed dynamic-spawn fixture from a known original MST name."""
import argparse,json,subprocess,sys
from pathlib import Path
MODS=Path(__file__).resolve().parents[3]
p=argparse.ArgumentParser()
for name in ('host','key','out'):p.add_argument('--'+name,type=Path,required=True)
p.add_argument('--world',default='M01');p.add_argument('--scene',default='1');p.add_argument('--template',default='m01-02-01')
p.add_argument('--position',nargs=3,type=float,default=[527.271,39.7425,395.149]);p.add_argument('--respawn-ms',type=int,default=5000)
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=False);project=out/'project';(project/'content').mkdir(parents=True)
rule={'schema':1,'spawns':[{'id':'probe','world':a.world,'scene':a.scene,'template':a.template,'position':a.position,'storyMin':0,'storyMax':2147483647,'respawnMs':a.respawn_ms}]}
(project/'content/rules.json').write_text(json.dumps(rule),encoding='utf8')
manifest={'format':1,'id':'p10.world_probe','role':'extension','version':'1.0.0','hostApi':'^1.0.0','requires':{'capabilities':['vk.world.spawns@1']},'resources':{'rules/world/probe':'content/rules.json'}}
(project/'mod.json').write_text(json.dumps(manifest),encoding='utf8');archive=out/'p10.world_probe.p4mod'
result=subprocess.run([sys.executable,'-B',str(MODS/'build.py'),str(project),str(archive),'--host',str(a.host),'--key',str(a.key)],capture_output=True,text=True,check=True)
report=json.loads(result.stdout);(out/'receipt.json').write_text(json.dumps(report,indent=2),encoding='utf8');print(json.dumps(report))
