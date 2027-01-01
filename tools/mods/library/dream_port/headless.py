"""Run first-person signed director in the host VM, without starting a game."""
import argparse,json,subprocess
from pathlib import Path

def run(root,host):
 profile=json.loads((root/'profile.json').read_bytes());lock=json.loads((root/'profile.lock').read_bytes());results=[]
 library = root / ('library' if (root/'library').is_dir() else 'packages')
 with subprocess.Popen([str(host),'session',str(library),str(root/'trust.json')],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as p:
  def require(c,m):
   if not c:raise ValueError(m)
  def reply():
   j=json.loads(p.stdout.readline());require(j.get('ok'),str(j));return j.get('data')
  def op(name,**x):p.stdin.write(json.dumps({'op':name,**x}).encode()+b'\n');p.stdin.flush();return reply()
  def call(value):
   r=op('service.json',api='camera.provider',owner='beifeng7p.first_person',version='^1.0.0',handler='director',value=value);require(r['provider']=='beifeng7p.first_person' and not r.get('fallback'),'wrong provider');results.append(r['result']);return r['result']
  reply();op('activate',request='presentation',profile=profile,lock=lock)
  a={'handle':'a','role':'1001','kind':'player','slot':0,'model':'101','visible':True,'position':[0,0,0]};b={'handle':'b','role':'','kind':'npc','slot':4,'model':'106','visible':True,'position':[0,0,136]}
  f={'event':'explore','actors':[a,b],'elapsed':750,'state':None,'controller':0,'manual':0,'pitch':0,'fov':90,'target':[0,57,136],'forward':[0,0,1],'action':'','speaker':'','blocked':False}
  x=call(f);require(x['observer']=='a' and 'viewport' not in x,'default should not show inset')
  y=call({**f,'state':x['state'],'action':'inset'});require('viewport' in y,'inset toggle')
  obs={'schema':1,'visible':True,'portrait':'shared.png','speaker':None,'identitySource':'unavailable',
       'camera':{'source':'game-camera.pose.target','kind':'point','position':[300,57,136],'entity':None},
       'occlusion':{'source':'world.segment','blocked':False,'target':'camera','dynamicObjects':False}}
  duplicate={**b,'handle':'c','slot':5,'position':[250,0,0]}
  blockedCamera={**obs,'portrait':None,'occlusion':{'source':'world.segment','blocked':True,'target':'camera','dynamicObjects':False}}
  z=call({**f,'event':'story','dialogueObservation':blockedCamera});require(z['viewport']['target']==[300,57,136],'occluded native target inset')
  z=call({**f,'event':'story','actors':[a,b,duplicate],'speaker':'106','dialogueObservation':obs});require(z['target']==[300,57,136],'must not guess from shared portrait')
  obj={**obs,'portrait':None,'speaker':{'kind':'object','name':'MO001','position':[250,20,50]},'identitySource':'explicit-story',
       'occlusion':{'source':'world.segment','blocked':True,'target':'speaker','dynamicObjects':False}}
  z=call({**f,'event':'story','dialogueObservation':obj});require(z['target']==[250,20,50] and z['viewport']['target']==[250,20,50],'explicit object and blocked')
  explicit={**obs,'speaker':{'kind':'npc','handle':'b','position':[0,57,136]},'identitySource':'explicit-story'}
  z=call({**f,'event':'story','dialogueObservation':explicit});require(z['target']==[0,57,136],'explicit NPC target')
  missing={**obs,'speaker':None,'camera':None};require(call({**f,'event':'story','dialogueObservation':missing})['yield'],'unknown must yield')
  require(call({**f,'event':'story'})['yield'],'older host must yield')
  require(call({**f,'actors':[]})['yield'],'absent actor fallback')
  child={**b,'model':'236J01','handle':'child'}
  scene={**f,'event':'story','actors':[a,b,child],'action':'cycle','dialogueObservation':obs}
  cue=call(scene)
  require(cue['observer']=='child' and cue['state']['role']=='1001','child beats adult and PageDown')
  young={**child,'model':'236','handle':'young'}
  cue=call({**scene,'actors':[a,young],'action':'','state':cue['state']})
  require(cue['observer']=='young','child model change')
  cue=call({**scene,'actors':[a,{**young,'visible':False}],'action':'','state':cue['state']})
  require(cue['observer']=='a','hidden child retained')
  for bad in ('223','236J02','236J01X','101X'):
   require(call({**scene,'actors':[{**child,'model':bad}]})['yield'],'invalid observer '+bad)
  fight={'event':'battle','actors':[{**a,'kind':'battle','slot':9},{**b,'kind':'battle','slot':23},{**a,'kind':'battle','slot':49,'position':[140,0,0]}],'elapsed':4012,'phase':3,'acting':23,'action':'','health':{'9':40,'23':66},'hurt':[],'state':None}
  z=call(fight);require(z['slot']==23 and z['target']==[140,43,0],'acting ally')
  z=call({**fight,'state':z['state'],'health':{'9':15,'23':66},'hurt':[{'slot':9,'before':40,'after':15}]});require(z['state']['hit']==[0,56,0],'wounded ally glance')
  op('activate',request='off',profile={'base':'pal4.base','enabled':[]});p.stdin.close();p.wait(timeout=20);require(p.returncode==0,'host exit')
 return {'ok':True,'responses':len(results),'scope':'headless signed provider; not a game or device test'}
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--root',type=Path,required=True);p.add_argument('--host',type=Path,required=True);a=p.parse_args();print(json.dumps(run(a.root,a.host)))
