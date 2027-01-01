"""Replay original battle, formation and skip controls on two sealed real players."""
import argparse,sys,shutil,contextlib,traceback
from drive import pc,android
from pathlib import Path
from fixture import sha, read, need, save, parse, PIN
from proof import FOUR, LINE, DEMO, SKIP, CASES, source, audit, parity
import re
HERE=Path(__file__).resolve().parent
BASE='pal4.base'

def prepare(a):
    sys.path[:0]=[str(a.mods/'library/tests'),str(a.mods/'library')]
    receipt=read(a.profiles/'receipt.json')
    catalog=sha(a.dist/'index.json')
    need(catalog==receipt['catalog'],'unrelated catalog and profiles')
    files=read(a.seal/'seal.json')['files']
    for name in ['pal4-windows-vulkan.exe','pal4_combat_host.dll','pal4_mod.exe']:
        need(sha(a.seal/'windows'/name)==files['windows/'+name]['sha256'],'bad seal: '+name)
    need(receipt['host']==files['windows/pal4_mod.exe']['sha256'],'profiles from different host')
    versions={LINE:('ShiZi-OuO','2.0.3','combat/formation-control'),
              DEMO:('ShiZi-OuO','1.2.4','battle/director'), SKIP:('Aither','0.1.5','interaction/combat')}
    index=read(a.dist/'index.json')['entries']
    for name in sorted(set(CASES[c] for c in a.cases)):
        p=a.profiles/name
        spec=index[name]
        author,version,resource=versions[name]
        lock=read(p/'profile.lock')
        need(read(p/'profile.json')==dict(base=BASE,enabled=[name]),'not the default single-owner plan')
        need(set(lock['packages'])=={BASE,name} and lock['resources'][resource]==name,'wrong resource winner')
        need((spec['origin']['author'],spec['origin']['version'])==(author,version),'wrong upstream')
        need(sha(p/'library'/(BASE+'.p4mod'))==lock['packages'][BASE]['digest'],'changed base')
        need(sha(p/'library'/(name+'.p4mod'))==lock['packages'][name]['digest']==spec['digest'] and
             read(p/'trust.json')[name]==spec['key'],'wrong archive/key')
        if name==DEMO:
            need(lock.get('saveBranch') and read(p/'blocks.json'),'missing branch/stream metadata')
            for key,size in read(p/'blocks.json').items():
                need(re.fullmatch('[0-9a-f]{64}',key) and (p.parent/'store'/key).stat().st_size==size,'missing stream')
    need(len(set(a.cases))==len(a.cases) and 0<a.seed<=65535,'duplicate case or invalid seed')
    need(sha(a.single)==PIN and sha(a.four)==FOUR,'fixture hash mismatch')
    parse(a.single.read_bytes(),1);parse(a.four.read_bytes(),4)
    return dict(seal=sha(a.seal/'seal.json'),catalog=catalog,seed=a.seed)

def plan_for(a,case):
    name=CASES[case]
    base=a.profiles/name
    if case not in ('timeline','three'):return base
    from assemble import run
    setting={'autoplay':True} if case=='timeline' else {'use_four_party':False}
    dest=a.out/'plans'/case
    if a.mode=='android':dest=a.desktop/'plans'/case
    if a.mode=='pc':
        dest.mkdir(parents=True,exist_ok=False)
        shutil.copytree(base/'library',dest/'library')
        shutil.copyfile(base/'trust.json',dest/'trust.json')
        save(dest/'profile.json',dict(base=BASE,enabled=[name],settings={name:setting}))
        if name==DEMO:
            shutil.copyfile(base/'blocks.json',dest/'blocks.json')
            store=dest.parent/'store';store.mkdir(exist_ok=True)
            for key in read(dest/'blocks.json'):
                src=base.parent/'store'/key
                need(not src.is_symlink() and sha(src)==key,'bad shared stream')
                # streams.cpp requires exactly one link, including on Windows.
                dst=store/key
                with src.open('rb') as inp,dst.open('xb') as out:
                    shutil.copyfileobj(inp,out,1024*1024)
                need(dst.stat().st_nlink==1 and sha(dst)==key,'stream copy mismatch')
        res=run(a.seal/'windows/pal4_mod.exe','apply',dest/'library',dest/'trust.json',dest/'profile.json',dest/'profile.lock')
        need(res['active'] and res['lock']==read(dest/'profile.lock'),'derived plan inactive')
    lock=read(dest/'profile.lock')
    need(lock['packages']==read(base/'profile.lock')['packages'] and read(dest/'trust.json')==read(base/'trust.json')
         and all(lock['settings'][name][k]==v for k,v in setting.items()),'not same packages and expected settings')
    return dest

def main(a):
    meta=prepare(a)
    if a.mode=='check':
        print('PASS offline identity, slot, profile, store-size and seal only',meta)
        return
    need(a.out and not a.out.resolve().is_relative_to(HERE.parents[4]) and not a.out.exists(),'need a new private directory outside checkout')
    need(a.data and a.data.is_dir(),'missing game data')
    if a.mode=='android':
        need(all([a.desktop,a.adb,a.serial,a.avd,a.ui,a.instrument_apk]),'require pc reference and marked AVD')
        need(not a.desktop.resolve().is_relative_to(HERE.parents[4]) and read(a.desktop/'run.json')==dict(meta,platform='pc'),
             'wrong pc reference')
    a.out.mkdir(exist_ok=False,parents=True)
    save(a.out/'run.json',dict(meta,platform=a.mode))
    bad=[]
    for case in a.cases:
        slot=a.single if source(case)==PIN else a.four
        lab=a.out/case
        print('START',case,flush=True)
        try:
            with (a.out/(case+'.log')).open('x',encoding='utf8') as log,contextlib.redirect_stdout(log):
                plan=plan_for(a,case)
                if a.mode=='pc':pc(a,case,lab,plan,slot,a.seal/'windows/pal4-windows-vulkan.exe')
                else:
                    ref_path=a.desktop/case/'proof.json'
                    ref=read(ref_path) if ref_path.is_file() else None
                    if ref:
                        need(ref['route']['lock']==sha(plan/'profile.lock'),'different lock before replay')
                    android(a,case,lab,plan,slot)
                evidence=audit(case,lab,plan,a.mode=='android',a.seed)
                need(sha(slot)==source(case),'source changed')
                if a.mode=='android':
                    save(lab/'observed.json',evidence)
                    need(ref is not None,'Android collected, no successful desktop run to pair')
                    parity(ref,evidence)
                save(lab/'proof.json',evidence)
            print('PASS',case,evidence['party']['staged'],evidence['moneyDelta'],evidence['xpDelta'],flush=True)
        except Exception as e:
            bad.append(case)
            with (a.out/(case+'.log')).open('a',encoding='utf8') as log:traceback.print_exc(file=log)
            print('FAIL',case,str(e)[:360],flush=True)
            if a.stop:break
    if bad:raise SystemExit('FAILED: '+', '.join(bad))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode',choices=['check','pc','android'])
    parser.add_argument('--cases',nargs='+',choices=list(CASES),default=['four','three','skip','timeline'])
    parser.set_defaults(mods=HERE.parents[2])
    for field in ('seal','profiles','dist','single','four','out','desktop','data','ui','adb','instrument_apk'):
        parser.add_argument('--'+field.replace('_','-'),type=lambda s:Path(s).resolve(),
                            required=field in ('seal','profiles','dist','single','four'))
    parser.add_argument('--seed',type=int,default=1);parser.add_argument('--duration',type=int,default=390)
    parser.add_argument('--stop',action='store_true')
    parser.add_argument('--serial');parser.add_argument('--avd')
    main(parser.parse_args())
