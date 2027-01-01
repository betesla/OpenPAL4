"""Launch a signed package trial through the verified PC engine handoff."""
import argparse
import shutil
from pathlib import Path
import subprocess
import uuid
from engines import EngineStore, mod_root_hash, _publish_runtime_lock
from handoff import _generation, verified_game
from manager import Manager, ManagerError
from trials import choices, prepare

def list_trials(manager):
    state=manager._state();root,_=_generation(manager,state.get('active'))
    return choices(manager.host,root)

def trial_command(args, options, trial_root, expected):
    """Keep the native same-branch gate intact. Clone only signed inputs, not progress."""
    args=list(args)
    folder=Path(trial_root)
    env=dict(options['env'])
    source=Path(env['PAL4_ENGINE_LOCK'])
    if (not folder.is_absolute() or folder.resolve()!=folder or
        (folder/'user/save/0.dat').resolve(strict=True)!=folder/'user/save/0.dat' or
        source!=Path(options['cwd'])/'profile.lock' or source.resolve(strict=True)!=source or
        '--world' in args or '--load-slot' in args):
        raise ManagerError('trial.path','Expected an independent DAT branch and a managed player')
    for flag,part in (('--save-root','user'),('--logs','logs')):
        if args.count(flag)!=1 or Path(args[args.index(flag)+1])!=source.parent/part:
            raise ManagerError('trial.path','Unexpected engine arguments')
        args[args.index(flag)+1]=folder/part
    origin=source.parent/'mod-root'
    if mod_root_hash(origin)!=expected:
        raise ManagerError('trial.changed','The signed generation changed')
    (folder/'logs').mkdir()
    target=folder/'mod-root'
    target.mkdir()
    shutil.copytree(origin/'library',target/'library')
    for name in ('profile.json','trust.json'):
        shutil.copyfile(origin/name,target/name)
    if mod_root_hash(target)!=expected:
        raise ManagerError('trial.changed','The copied generation changed')
    with source.open('rb') as src,(folder/'profile.lock').open('xb') as dst:
        shutil.copyfileobj(src,dst)
    with (folder/'profile.lock').open('rb') as src,(target/'lock.json').open('xb') as dst:
        shutil.copyfileobj(src,dst)
    _publish_runtime_lock(folder,env['PAL4_ENGINE_LOCK_SHA256'])
    env['PAL4_ENGINE_LOCK']=str(folder/'profile.lock')
    return args+['--load-slot','0'],dict(options,env=env,cwd=folder)


def run(manager,store,package,trial,*,data,manager_exe=None,ui=None):
    active=manager._state().get('active');root,_=_generation(manager,active)
    parent=manager.root/'trials';parent.mkdir(exist_ok=True)
    if parent.resolve()!=parent:raise ManagerError('trial.path','Trial root is a link')
    folder=parent/uuid.uuid4().hex;folder.mkdir()
    expected=mod_root_hash(root)
    result=prepare(manager.host,root,package,trial,folder/'user')
    def launch(args,**options):
        if manager._state().get('active')!=active:raise ManagerError('trial.stale','Active plan changed before launch')
        args,options=trial_command(args,options,folder,expected)
        return subprocess.run(args,**options)
    launched=verified_game(manager,store,run=launch,manager_exe=manager_exe,data=data,require_data=True,ui=ui)
    launched['sourceBranch']=launched['privateBranch']
    launched['privateBranch']=str(folder)
    return {'trial':result,'launch':launched}

if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--manager-root',type=Path,required=True);p.add_argument('--host',type=Path,required=True);p.add_argument('--engine-root',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--package',required=True);p.add_argument('--trial',required=True);a=p.parse_args()
 print(run(Manager(a.manager_root,a.host),EngineStore(a.engine_root),a.package,a.trial,data=a.data))
