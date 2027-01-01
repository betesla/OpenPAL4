"""Build two signed TS directors from the same private, previously verified actor library."""
import argparse,json,shutil,subprocess,sys,tempfile
from pathlib import Path
from extract import ROOT,OWNER,HERE,sha,write
from pack import BASE,HOST,KEY,TOOLS,Project,KEY_SCENE
OUT=ROOT.parents[1]/'p8/feast'

def build(profile,root,source=ROOT.with_name('feast3'),host=HOST,key=KEY):
    trio=profile=='trio'
    doc=json.loads((source/OWNER/'mod.json').read_bytes())
    def read(k):return (source/OWNER/doc['resources'][k]).read_bytes()
    scene=json.loads(read(KEY_SCENE))
    old=scene['interaction']
    stage=json.loads(read('venue/staging/banquet'))
    owner='local.trio' if trio else OWNER
    name='trio' if trio else 'banquet'
    out=root/profile
    out.mkdir(parents=True,exist_ok=True)
    lib=out/'library'
    lib.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        p=Project(Path(tmp),owner)
        p.manifest['version']='1.1.0' if trio else '1.4.0'
        p.manifest.setdefault('requires',{})['capabilities']=['vk.scene.director@1','vk.scene.patch@1','vk.fx.emit@1']
        models={}
        cast=old['roster'][:4] if trio else old['roster']
        for r in cast:models[r['id']]=[]
        if not trio:models.update(cup=[],jug=[])
        for k in doc['resources']:
            if k.startswith(('vfs/scene-assets/','stream/scene-assets/')):
                prefix,cat,pkg,model,member=k.split('/',4)
                if model not in models:continue
                if member.startswith('clips/'):
                    clip=member[6:-4]
                    if trio and clip not in ('idle','dance2'):continue
                    models[model].append(clip)
                p.add('/'.join([prefix,cat,owner,model,member]),read(k))
            if k.startswith('notices/') or (not trio and k.startswith('economy/')):p.add(k,read(k))
        tracks={}
        for i,song in enumerate(old['songs']):
            if trio and i!=2:continue
            tracks['t'+str(i)]={k:song[k] for k in ('camera','duration','audio')}
            k=f"stream/scene-audio/{OWNER}/{song['audio']}.mp3"
            p.add(k.replace(OWNER,owner),read(k))
        d=dict(director='direct',models=models,tracks=tracks,wallet=not trio,alternate=old['alternate'])
        if not trio:
            d.update(nativeActors=True,npc=old['npc'],near=150,preload={m:[c for c in clips if c.startswith('c') or c=='walk']
                                                  for m,clips in models.items() if clips})
        scene.update(actors=[],interaction=d,controls=dict(choice='press'))
        p.add('scene/'+name,scene)
        write(out/'scene.json',scene)
        buttons=[dict(id=str(i),type='button',text='演出',action='press',value=i,
                      x=6+90*(i%2),y=62+44*(i//2),width=88,height=42) for i in range(4 if trio else 16)]
        p.add('ui/panels/'+name,dict(format=1,id=name,scene='scene/'+name,controls=buttons))
        p.manifest['provides']={'ui.actions':dict(version='1.0.0',multi=True,methods=['press']),
                'scene.director':dict(version='1.0.0',multi=True,structured=dict(direct=dict(input='json',output='json')))}
        code='const cast:any[]='+json.dumps(cast,ensure_ascii=False)+';\n'
        if not trio:
            for s in old['songs']:del s['camera']
            del old['roster']
            code+='const staging:any='+json.dumps(stage)+';\nconst venue:any='+json.dumps(old,ensure_ascii=False)+';\n'
        code+=(HERE/'scene.ts').read_text('utf8')+(HERE/(profile+'.ts')).read_text('utf8')
        p.save(code)
        target=Path(tmp)/(owner+'.p4mod')
        subprocess.run([sys.executable,'-B',TOOLS/'build.py',p.dir,target,'--host',host,'--key',key],check=True,stdout=subprocess.DEVNULL)
        target.replace(lib/target.name)
        (out/'director.ts').write_text(code,'utf8')
    pub=subprocess.check_output(['node',TOOLS/'sign.cjs','public',key]).decode().strip()
    shutil.copyfile(source/'library/pal4.base.p4mod',lib/'pal4.base.p4mod')
    write(out/'trust.json',{'pal4.base':json.loads((source/'trust.json').read_bytes())['pal4.base'],owner:pub})
    write(out/'profile.json',dict(base='pal4.base',enabled=[owner]))
    result=subprocess.run([host,'plan',lib,out/'trust.json',out/'profile.json'],stdout=subprocess.PIPE)
    plan=json.loads(result.stdout)
    if not plan['ok']:raise ValueError(str(plan)[:700])
    write(out/'lock.json',plan['data']['lock'])
    print(out,plan['data']['lockSha256'])
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=OUT)
    parser.add_argument('--host',type=Path,default=HOST)
    args=parser.parse_args()
    for profile in ('trio','festival'):build(profile,args.root,host=args.host)
