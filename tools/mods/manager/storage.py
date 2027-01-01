"""Read-only reference and space accounting for manager-owned content.

Never collect data: incomplete or corrupt references are reported as unknown.
Generation snapshots remain independently owned until their lifecycle is explicit.
"""
import contextlib, json, os, re, shutil, tempfile
from pathlib import Path
from manager import ManagerError, atomic, file_digest, identity

def report(manager,engine=None):
    # Match the shared handoff lock order: manager first, then engine.
    with manager._writer(), (engine._exclusive() if engine is not None else contextlib.nullcontext()):
        return _report_locked(manager,engine)

def _report_locked(manager,engine):
    state=manager._state(); scopes={}; problems=[]; archives={}; blocks={}
    def add(scope,rows,library_root=None):
        if not isinstance(rows,dict):problems.append({'scope':scope,'reason':'invalid installed index'});return
        for package,row in rows.items():
            if not isinstance(row,dict) or not isinstance(row.get('sha256'),str) or not isinstance(row.get('key'),str):
                problems.append({'scope':scope,'package':package,'reason':'invalid record'});continue
            try:
                identity(package);sha=row['sha256']
                if not re.fullmatch(r'[0-9a-f]{64}',sha) or not re.fullmatch(r'[0-9a-f]{64}',row['key']):raise ValueError('invalid digest or signer')
            except (ValueError,ManagerError):
                problems.append({'scope':scope,'package':package,'reason':'invalid content identity'});continue
            ref=archives.setdefault(sha,{'packages':set(),'scopes':set(),'size':0,'verified':False})
            ref['packages'].add(package);ref['scopes'].add(scope)
            path=(library_root/(package+'.p4mod')) if library_root else manager.root/'store'/(sha+'.p4mod')
            if not path.is_file() or path.is_symlink():
                # A generation has a separate immutable copy; use it only for
                # reading its own pinned manifest, never to claim store health.
                gen=manager.root/'generations'/scope.removeprefix('generation:')/'library'/(package+'.p4mod') if scope.startswith('generation:') else None
                path=gen if gen and gen.is_file() and not gen.is_symlink() else path
            try:
                if not path.is_file() or path.is_symlink() or file_digest(path)!=sha:raise ValueError('missing or corrupt archive')
                ref['size']=path.stat().st_size
                if path.parent==manager.root/'store':ref['verified']=True
                with tempfile.TemporaryDirectory(dir=manager.root) as temp:
                    trust=Path(temp)/'trust.json';atomic(trust,{package:row['key']})
                    manifest=manager._call('inspect',path,trust)
                    if manifest.get('id')!=package or manifest.get('digest')!=sha:raise ValueError('archive identity mismatch')
                    expected=manager._blocks.lengths(manager._call('stream-plan',path,trust))
                for block,size in expected.items():
                    entry=blocks.setdefault(block,{'size':size,'scopes':set(),'packages':set()})
                    if entry['size']!=size:raise ValueError('inconsistent block length')
                    entry['scopes'].add(scope);entry['packages'].add(package)
            except (OSError,ValueError,ManagerError) as e:problems.append({'scope':scope,'package':package,'reason':str(e)})
    add('installed',state.get('installed',{}))
    for name,record in state.get('works',{}).items():
        previous=record.get('previous') or {}
        if previous.get('installed'):add('work-rollback:'+name,previous['installed'])
    generations=manager.root/'generations'
    for root in sorted(generations.glob('candidate-*')):
        if root.is_symlink() or not root.is_dir():problems.append({'scope':str(root),'reason':'invalid generation path'});continue
        try:
            import json
            add('generation:'+root.name,json.loads((root/'installed.json').read_text(encoding='utf8')))
        except (OSError,ValueError) as e:problems.append({'scope':str(root),'reason':str(e)})
    for field in ('active','previous'):
        name=state.get(field)
        if name and (not isinstance(name,str) or not re.fullmatch(r'candidate-[0-9a-f]{32}',name) or not (generations/name).is_dir()):
            problems.append({'scope':field,'reason':'referenced generation missing or invalid'})
    if engine is not None:
        try:
            engine_state=engine._state()
            if engine_state.get('pending'):problems.append({'scope':'engine','reason':'pending engine transaction'})
            for branch in sorted(engine.branches.iterdir()):
                if not re.fullmatch('[0-9a-f]{32}',branch.name):continue
                if branch.is_symlink() or not branch.is_dir():problems.append({'scope':str(branch),'reason':'invalid engine branch'});continue
                modroot=branch/'mod-root'
                if not modroot.exists():continue
                if modroot.is_symlink() or not modroot.is_dir():problems.append({'scope':str(branch),'reason':'invalid engine mod root'});continue
                try:
                    lock=json.loads((branch/'profile.lock').read_text(encoding='utf8'))
                    trust=json.loads((modroot/'trust.json').read_text(encoding='utf8'))
                    rows={name:{'sha256':item['digest'],'key':trust[name]} for name,item in lock['packages'].items()}
                    add('engine:'+branch.name,rows,modroot/'library')
                except (OSError,ValueError,KeyError,TypeError) as e:problems.append({'scope':str(branch),'reason':str(e)})
        except (OSError,ValueError,KeyError,TypeError) as e:problems.append({'scope':'engine','reason':str(e)})
    else:
        problems.append({'scope':'engine','reason':'engine store not supplied; external branch references unknown'})
    result_blocks={}
    for name,entry in blocks.items():
        try:manager._blocks._read(manager._blocks.path/name,entry['size'],cached=False);health='verified'
        except (OSError,ManagerError):health='missing-or-corrupt'
        result_blocks[name]={'size':entry['size'],'health':health,'scopes':sorted(entry['scopes']),'packages':sorted(entry['packages'])}
    result_archives={name:{**entry,'scopes':sorted(entry['scopes']),'packages':sorted(entry['packages'])} for name,entry in archives.items()}
    return {'archives':result_archives,'blocks':result_blocks,'errors':problems,'complete':not problems,
            'active':state.get('active'),'rollback':state.get('previous'),'binding':state.get('binding'),
            'freeBytes':shutil.disk_usage(manager.root).free,'collectionAllowed':False,
            'note':'Read-only; all candidate generations and supplied engine branches are retained. OS caches are not inventoried.'}

def estimate(manager, archive_bytes, block_lengths):
    manager._blocks.lengths(block_lengths)
    if type(archive_bytes) is not int or archive_bytes<0:raise ManagerError('storage.invalid','Invalid archive size')
    missing=0;reuse=0
    for name,size in block_lengths.items():
        try:manager._blocks._read(manager._blocks.path/name,size,cached=False);reuse+=size
        except (OSError,ManagerError):missing+=size
    # Download + verified temporary replacement may coexist. Candidate snapshot
    # copies and active/rollback generations are deliberately never subtracted.
    needed=archive_bytes*2+missing*2
    return {'archiveBytes':archive_bytes,'blockMissingBytes':missing,'blockReuseBytes':reuse,
            'conservativeAdditionalBytes':needed,'freeBytes':shutil.disk_usage(manager.root).free,
            'fits':shutil.disk_usage(manager.root).free>=needed,
            'assumptions':'one incoming archive plus candidate copy; one download plus temporary per missing block; excludes UI and engine branches'}

def collect(manager, engine, *, dry_run=True):
    """Explicit locked GC of unreferenced content-addressed cache files only.

    All unknown references, private trial branches and recovery stages block
    collection. Downloads are pinned by task/partial digest even when paused.
    """
    if engine is None: raise ManagerError('storage.unknown','Engine store required')
    with manager._writer(),engine._exclusive():
        snapshot=_report_locked(manager,engine)
        if not snapshot['complete']:raise ManagerError('storage.incomplete','Reference inventory incomplete',errors=snapshot['errors'])
        trial_root=manager.root/'trials'
        if trial_root.exists() and (trial_root.is_symlink() or any(trial_root.iterdir())):
            raise ManagerError('storage.trials','Private trial branches must be retained; collection disabled')
        if any((manager.root/'generations').glob('stage-*')):
            raise ManagerError('storage.pending','Unpublished stages prevent collection')
        pinned=set()
        for task in (manager.root/'tasks').glob('*.json'):
            if task.is_symlink() or not task.is_file():raise ManagerError('storage.pending','Unsafe task record')
            try:
                row=json.loads(task.read_text(encoding='utf8'));sha=row['sha256']
                if not isinstance(sha,str) or not re.fullmatch('[0-9a-f]{64}',sha):raise ValueError('invalid task digest')
                pinned.add(sha)
            except (OSError,ValueError,KeyError,TypeError) as e:raise ManagerError('storage.pending','Cannot inspect task') from e
        for part in (manager.root/'downloads').glob('*.part'):
            if part.is_symlink() or not part.is_file():raise ManagerError('storage.pending','Unsafe partial download')
            if re.fullmatch('[0-9a-f]{64}\\.part',part.name):pinned.add(part.name[:64])
            else:raise ManagerError('storage.pending','Unknown partial download')
        refs=set(snapshot['archives']) | set(snapshot['blocks']) | pinned
        candidates=[]
        for folder,pattern,suffix in ((manager.root/'store',r'[0-9a-f]{64}\.p4mod','.p4mod'),(manager._blocks.path,r'[0-9a-f]{64}','')):
            if not folder.exists():continue
            manager._blocks._stat(folder,directory=True)
            for path in folder.iterdir():
                if not re.fullmatch(pattern,path.name):continue
                sha=path.name[:-len(suffix)] if suffix else path.name
                if sha in refs:continue
                info=manager._blocks._stat(path)
                candidates.append((path,info))
        total=sum(info.st_size for _,info in candidates)
        if not dry_run:
            for path,initial in candidates:
                current=manager._blocks._stat(path)
                if manager._blocks._stamp(current)!=manager._blocks._stamp(initial):raise ManagerError('storage.changed','Cache changed during collection')
                path.unlink()
        return {'dryRun':dry_run,'files':len(candidates),'bytes':total,
                'items':[str(path.relative_to(manager.root)) for path,_ in candidates],
                'protectedDownloadDigests':len(pinned),'trialBranchesRetained':True}
