"""Explicit, local-only resource authorization for a private MOD runtime root."""
import re
import shutil
import uuid
from pathlib import Path
from outfit_grants import collect, wardrobe_writer
from manager import ManagerError, atomic, file_digest

_KEY = re.compile(r"actors/palactor/[a-z0-9_-]+/[a-z0-9_.-]+\.(?:dff|png|dds|anm)\Z")
_ID = re.compile(r"[A-Za-z0-9_-]{1,64}\Z")

def inspect(manager, package):
    """List verified actor resources before player consent."""
    import tempfile
    with manager._writer():
        row=manager._state()['installed'].get(package)
        if not row: raise ManagerError('wardrobe.missing','Package is not installed')
        source=manager.root/'store'/(row['sha256']+'.p4mod')
        if file_digest(source)!=row['sha256']: raise ManagerError('wardrobe.hash','Installed archive changed')
        with tempfile.TemporaryDirectory(dir=manager.root) as tmp:
            trust=Path(tmp)/'trust.json';atomic(trust,{package:row['key']})
            manifest=manager._call('inspect',source,trust)
        if manifest.get('id')!=package or manifest.get('digest')!=row['sha256']:
            raise ManagerError('wardrobe.identity','Signed identity mismatch')
        return {'package':package,'author':row.get('author',''),'digest':row['sha256'],'signer':row['key'],
                'resources':sorted(k for k in manifest.get('resources',{}) if _KEY.fullmatch(k))}

def authorize(manager, runtime_root, package, actor, part, keys):
    """Publish one confirmed actor/part without dropping other selections."""
    import json
    root = Path(runtime_root).resolve(strict=True)
    if not (root / 'profile.json').is_file() or not ((root / 'lock.json').is_file() or (root / 'profile.lock').is_file()):
        raise ManagerError('wardrobe.root', 'Expected a private MOD runtime root')
    actor=actor.lower()
    if not _ID.fullmatch(actor) or not _ID.fullmatch(part) or not keys or len(keys)>256 or len(set(keys))!=len(keys):
        raise ManagerError('wardrobe.input', 'Invalid actor, part or resource list')
    prefix=f'actors/palactor/{actor}/'
    if any(not isinstance(k,str) or not _KEY.fullmatch(k) or not k.startswith(prefix) for k in keys):
        raise ManagerError('wardrobe.input', 'Resource must belong to the selected actor')
    with manager._writer(), wardrobe_writer(root):
        row=manager._state()['installed'].get(package)
        if not row: raise ManagerError('wardrobe.missing', 'Package is not installed')
        source=manager.root/'store'/(row['sha256']+'.p4mod')
        if file_digest(source)!=row['sha256']: raise ManagerError('wardrobe.hash','Installed archive changed')
        base=root/'wardrobe'; revisions=base/'revisions'; revisions.mkdir(parents=True,exist_ok=True)
        rev=uuid.uuid4().hex; stage=revisions/('stage-'+rev); stage.mkdir(); lib=stage/'library';lib.mkdir()
        try:
            grants=[];selections=[];trust={}
            active=base/'active.json'
            if active.exists():
                previous=json.loads(active.read_text(encoding='utf8')).get('revision')
                if previous is not None:
                    if not re.fullmatch('[0-9a-f]{32}',previous): raise ManagerError('wardrobe.invalid','Bad previous revision')
                    old=revisions/previous
                    spec=json.loads((old/'grant.json').read_text(encoding='utf8'))
                    oldtrust=json.loads((old/'trust.json').read_text(encoding='utf8'))
                    selections=[x for x in spec['selections'] if (x['actor'],x['part'])!=(actor,part)]
                    needed={x['package'] for x in selections}
                    grants=[x for x in spec['grants'] if x['owner'] in needed]
                    for grant in grants:
                        ident=grant['owner'];oldfile=old/'library'/(ident+'.p4mod')
                        if file_digest(oldfile)!=grant['digest'] or oldtrust[ident]!=grant['signer']:
                            raise ManagerError('wardrobe.identity','Previous authorization changed')
                        shutil.copyfile(oldfile,lib/(ident+'.p4mod'));trust[ident]=grant['signer']
            if package in trust and (trust[package]!=row['key'] or file_digest(lib/(package+'.p4mod'))!=row['sha256']):
                raise ManagerError('wardrobe.identity','Other parts still use a different package revision')
            if package not in trust:shutil.copyfile(source,lib/(package+'.p4mod'));trust[package]=row['key']
            atomic(stage/'trust.json',trust)
            manifest=manager._call('inspect',lib/(package+'.p4mod'),stage/'trust.json')
            if manifest.get('id')!=package or manifest.get('digest')!=row['sha256']:
                raise ManagerError('wardrobe.identity','Signed identity mismatch')
            if any(k not in manifest.get('resources',{}) for k in keys):
                raise ManagerError('wardrobe.resource','Resource is not declared by the signed package')
            used={x['resource'] for x in selections}
            if used.intersection(keys):raise ManagerError('wardrobe.conflict','Another part already selects this resource')
            grant=next((x for x in grants if x['owner']==package),None)
            if grant is None:
                grant={'owner':package,'digest':row['sha256'],'signer':row['key'],'keys':[]};grants.append(grant)
            grant['keys']=sorted(set(grant['keys'])|set(keys))
            selections += [{'schema':1,'actor':actor,'part':part,'package':package,'digest':row['sha256'],
                            'signer':row['key'],'resource':key} for key in keys]
            atomic(stage/'grant.json',{'schema':1,'grants':grants,'selections':selections})
            stage.rename(revisions/rev);atomic(base/'active.json',{'schema':1,'revision':rev})
            return {'revision':rev,'package':package,'keys':keys,'refresh':'live-scene'}
        finally:
            if stage.exists(): shutil.rmtree(stage)

def revoke(runtime_root):
    root=Path(runtime_root).resolve(strict=True)
    if not (root/'profile.json').is_file() or not ((root/'lock.json').is_file() or (root/'profile.lock').is_file()):
        raise ManagerError('wardrobe.root','Expected a private MOD runtime root')
    with wardrobe_writer(root) as folder:
        (folder / 'candidates.json').unlink(missing_ok=True)
        atomic(folder / 'active.json',{'schema':1,'revision':None})

if __name__ == '__main__':
    import argparse, json
    from manager import Manager
    parser=argparse.ArgumentParser(description='Explicit local actor resource authorization; never enables package code')
    parser.add_argument('--manager',required=True);parser.add_argument('--host',required=True);parser.add_argument('--root',required=True)
    sub=parser.add_subparsers(dest='action',required=True)
    a=sub.add_parser('authorize');a.add_argument('--package',required=True);a.add_argument('--actor',required=True);a.add_argument('--part',required=True);a.add_argument('--key',action='append',required=True)
    a.add_argument('--confirm',action='store_true',help='Confirm authorizing exactly the listed package resources')
    a=sub.add_parser('collect', help='Publish an exact list of actor resource grants to the game')
    a.add_argument('--choices',type=Path,required=True)
    a.add_argument('--confirm',action='store_true')
    sub.add_parser('revoke')
    a=sub.add_parser('inspect');a.add_argument('--package',required=True)
    args=parser.parse_args()
    if args.action=='authorize':
        if not args.confirm: parser.error('Explicit --confirm is required')
        result=authorize(Manager(args.manager,args.host),args.root,args.package,args.actor,args.part,args.key)
    elif args.action=='collect':
        result=collect(Manager(args.manager,args.host),args.root,json.loads(args.choices.read_bytes()),confirmed=args.confirm)
    elif args.action=='inspect':
        result=inspect(Manager(args.manager,args.host),args.package)
    else:
        revoke(args.root);result={'revoked':True,'refresh':'live-scene'}
    print(json.dumps(result,ensure_ascii=False))
