"""Build the privately signed, manual-play scene from extract.py's verified bank."""
import json,subprocess,shutil,struct,tempfile
from extract import ROOT,OWNER,RELEASES,SOURCE,Local,sha,write
from port import Project,TOOLS,sys
from pathlib import Path

LAB=ROOT.parents[1]
KEY=LAB/'ports/events/v1/private.pem'
HOST=LAB/'vm/pal4_mod.exe'
BASE=LAB/'p3/official2'
KEY_SCENE='scene/banquet'
MATS=[[-96.35,7.5,303.45,180],[-25.95,7.5,314.25,180],[-96.35,7.5,-482.3,0],[-25.95,7.5,-493.1,0]]

def member(row):
    index,code,alias,name,*_=row
    family={'108':'慕容紫英','玄霄·变身':'玄霄','狐三太爷':'狐三大爷'}.get(name,name)
    if code=='108': name='紫英·别装'
    elif name==code:name='客人·'+code
    price=(1000 if family in ('云天河','韩菱纱','柳梦璃','慕容紫英') else
           800 if family in ('玄霄','夙玉','九天玄女') else
           500 if family in ('夙瑶','青阳','重光','云天青') else
           300 if code.startswith('2') or code in ('B18','B09') else
           200 if code[0] in '45B' else 100 if code in ('308','310','312','325') else
           10 if name.startswith('客人') else 50)
    return dict(id=alias.lower(),family=family,name=name,price=price)

def prepare(root=ROOT,key=KEY,base=BASE,host=HOST):
    with tempfile.TemporaryDirectory(dir=root) as stage:
        _sign(root,key,base,host,Path(stage))

def _sign(root,key,base,host,stage):
    data=json.loads((root/'assets.json').read_bytes())
    cast=Local(RELEASES,'cast')
    p=Project(stage,OWNER)
    p.manifest['version']='1.2.9'
    roster=[member(r) for r in data['rows']]
    for k,d in data['desc'].items(): p.add(k,d)
    actors=[]
    for alias,actions in [('DTH',[16,19,21]),('DHS',[16,17,18]),('DML',[16,17,18]),('DZY',[16,17,18]),('DAI',[20])]:
        model=alias.lower()
        clips=[]
        for i,num in enumerate(actions):
            path=f'gamedata/PALActor/{alias}/C{num}.anm'
            raw=bytearray(cast.read(path))
            # RW's node-count scan divides signed offsets by 36. A generated
            # -1 truncates to zero and makes key zero its own predecessor.
            for offset in range(64,len(raw),36):
                if struct.unpack_from('<i',raw,offset)[0]==-1:struct.pack_into('<i',raw,offset,-36)
            raw=bytes(raw)
            # Short attendant and seated gestures travel in the package.
            p.add(f'vfs/scene-assets/{OWNER}/{model}/clips/c{num}.anm',raw)
            clips.append(dict(clip=f'c{num}',at=i))
        actors.append(dict(id=model,model='asset:'+model,path=[[0,*MATS[0]]],clips=clips))
    lines=(SOURCE/'realtime/feast.inc').read_text('utf-8-sig')
    chat={}
    import re
    for name,review,talk in re.findall('name==L"([^"]+)"\\)line=review\\?L"([^"]+)":L"([^"]+)"',lines):
        chat[name]=[talk,review]
    guests=[dict(id=roster[n]['id'],name=roster[n]['name'],lines=chat[roster[n]['name']]) for n in [0,1,3]]
    for track in data['tracks']:
        for frame in track['camera']:
            for j in (1,4): frame[j]=round(frame[j]+66,4)
            for j in (3,6): frame[j]=round(frame[j]+45,4)
    interaction=dict(npc='4041',near=150,alternate='Q04/CN11Y',seats=MATS,stage=[0,-38.88,0],
         gap=39,tip=10,roster=roster,songs=data['tracks'],guests=guests,host='dth',server='dai',
         intro='月桂：客官，请自选席位。')
    p.add(KEY_SCENE,dict(schema=1,map='Q04/CN11',absolute=True,duration=3600,
          actors=actors,camera=[[0,0,26,248,0,0,0]],controls=dict(choice='press',stop='leave'),interaction=interaction))
    p.add('economy/venue/'+OWNER,dict(schema=1,maxDebit=5000))
    buttons=[dict(id=str(i),type='button',text='入宴',action='leave' if i==15 else 'press',value=i,
                  x=6+90*(i%2),y=62+44*(i//2),width=88,height=42) for i in range(16)]
    p.add('ui/panels/feast',dict(format=1,id='feast',scene=KEY_SCENE,controls=buttons))
    for i,file in enumerate(sorted((root/'notices').rglob('*'))):
        if file.is_file(): p.add('notices/feast/'+str(i),file.read_bytes())
    p.manifest['provides']['ui.actions']=dict(version='1.0.0',multi=True,methods=['press','leave'])
    p.save('function init():number{return 0;}\nfunction press(n:number):number{return n>=0&&n<15?n:-1;}\nfunction leave(n:number):number{return n;}\n')
    lib=root/'library'
    lib.mkdir(exist_ok=True)
    subprocess.run([sys.executable,'-B',TOOLS/'build.py',p.dir,stage/(OWNER+'.p4mod'),'--host',host,'--key',key],check=True,stdout=subprocess.DEVNULL)
    (stage/(OWNER+'.p4mod')).replace(lib/(OWNER+'.p4mod'))
    if (root/OWNER).exists():
        (root/OWNER).rename(stage/'old_project')
    p.dir.rename(root/OWNER)
    pub=subprocess.check_output(['node',TOOLS/'sign.cjs','public',key]).decode().strip()
    shutil.copyfile(base/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
    write(root/'trust.json',{'pal4.base':json.loads((base/'trust.json').read_bytes())['pal4.base'],OWNER:pub})
    write(root/'profile.json',dict(base='pal4.base',enabled=[OWNER]))
    print(root,pub,sha((lib/(OWNER+'.p4mod')).read_bytes()))
if __name__=='__main__':prepare()
