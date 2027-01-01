"""Explicit local work snapshots over Manager's existing verified transaction store.

Work metadata is user-approved, never an authentication authority: install_batch
verifies each package with separately trusted keys. Legacy packages need no work.
"""
import copy
import re
import tempfile
from pathlib import Path
from manager import ManagerError, atomic, identity, read, single_writer, file_digest

class Works:
    def __init__(self, manager): self.manager=manager
    def _writer(self): return self.manager._writer()

    def _derive(self, state, ids):
        manifests={}; keys=set()
        for name in sorted(ids):
            row=state['installed'].get(name)
            if not row: raise ManagerError('work.incomplete','Work member not installed',package=name)
            keys.add(row['key'])
            with tempfile.TemporaryDirectory(dir=self.manager.root) as tmp:
                trust=Path(tmp)/'trust.json';atomic(trust,{name:row['key']})
                manifests[name]=self.manager._call('inspect',self.manager.root/'store'/(row['sha256']+'.p4mod'),trust)
        if len(keys)!=1: raise ManagerError('work.signer','Work members have different signing keys')
        first=manifests[sorted(ids)[0]]; declaration=first.get('work'); version=first.get('version')
        if not isinstance(declaration,dict) or set(declaration)!={'id','name','members','families'} or set(declaration.get('members',[]))!=set(ids):
            raise ManagerError('work.declaration','Missing or incomplete signed work declaration')
        for name,manifest in manifests.items():
            if manifest.get('work')!=declaration or manifest.get('version')!=version or manifest.get('digest')!=state['installed'][name]['sha256']:
                raise ManagerError('work.declaration','Signed work declarations or versions disagree',package=name)
        work={'id':declaration['id'],'version':version,'packages':[{'id':name,'version':version,'sha256':state['installed'][name]['sha256']} for name in sorted(ids)]}
        self._validate(work)
        return {'work':work,'name':declaration['name'],'families':declaration['families'],'signer':next(iter(keys)), 'manifests':manifests}

    def describe(self, work_id):
        state=self.manager._state(); record=state.get('works',{}).get(work_id)
        if not record: raise ManagerError('work.missing','Work not installed')
        info=self._derive(state,{p['id'] for p in record['current']['packages']})
        if info['work']!=dict(record['current'],packages=sorted(record['current']['packages'],key=lambda p:p['id'])):
            raise ManagerError('work.identity','Stored work no longer matches signed manifests')
        info['canRollback']=bool(record.get('previous'));return info

    def list(self):
        return [self.describe(name) for name in sorted(self.manager._state().get('works',{}))]

    def families(self, work_id):
        info=self.describe(work_id); result={}
        for prefix in info['families']:
            owners={name for name,manifest in info['manifests'].items() if any(k.startswith(prefix) for k in manifest.get('resources',{}))}
            if len(owners)!=1: raise ManagerError('work.family','Family must belong to one work package',family=prefix)
            result[prefix]=next(iter(owners))
        return result

    @staticmethod
    def _validate(work):
        if not isinstance(work,dict) or set(work)!={'id','version','packages'}: raise ManagerError('work.invalid','Expected id, version and packages')
        identity(work['id'])
        if not isinstance(work['version'],str) or not work['version'] or len(work['version'])>128: raise ManagerError('work.invalid','Invalid work version')
        packages=work['packages']
        if not isinstance(packages,list) or not packages or len(packages)>512: raise ManagerError('work.invalid','Invalid work members')
        seen=set()
        for p in packages:
            if not isinstance(p,dict) or set(p)!={'id','version','sha256'}: raise ManagerError('work.invalid','Expected exact member identity')
            identity(p['id'])
            if p['id'] in seen or not isinstance(p['version'],str) or not p['version'] or not isinstance(p['sha256'],str) or not re.fullmatch('[0-9a-f]{64}',p['sha256']): raise ManagerError('work.invalid','Invalid or duplicate member')
            seen.add(p['id'])
        return seen

    @single_writer
    def install(self, work, entries, *, approved_authors=(), cancelled=None, progress=None):
        m=self.manager; ids=self._validate(work); state=m._state()
        entries=list(entries)
        if len(entries)!=len(ids) or {e.get('id') for e in entries}!=ids: raise ManagerError('work.members','Install requires the complete work')
        expected={p['id']:p for p in work['packages']}
        for entry in entries:
            p=expected[entry['id']]
            if entry.get('version')!=p['version'] or entry.get('sha256')!=p['sha256']: raise ManagerError('work.identity','Install entry differs from work')
        groups=state.setdefault('works',{})
        for other, record in groups.items():
            if other!=work['id'] and ids.intersection(p['id'] for p in record['current']['packages']): raise ManagerError('work.overlap','Package already belongs to another work')
        prior=groups.get(work['id'])
        if prior and set(p['id'] for p in prior['current']['packages'])!=ids: raise ManagerError('work.members','Work upgrades must retain the same members')
        old={name:copy.deepcopy(state['installed'].get(name)) for name in ids}
        m._install_batch(state,entries,approved_authors=approved_authors,cancelled=cancelled,progress=progress)
        derived=self._derive(state,ids)['work']
        if derived != dict(work,packages=sorted(work['packages'],key=lambda p:p['id'])): raise ManagerError('work.declaration','Work metadata does not match signed packages')
        if prior and any(old[name] is None for name in ids): raise ManagerError('work.incomplete','Prior work is incomplete')
        atomic(m.root/'state.json',state)
        return copy.deepcopy(state['works'][work['id']])

    def import_entries(self, author, entries):
        state=self.manager._state(); trusted=state['authors'].get(author)
        if not trusted: raise ManagerError('trust.unknown','Author is not trusted')
        rows=[]; declaration=None; version=None
        for entry in entries:
            package=identity(entry['id']);path=Path(entry['path']);sha=file_digest(path)
            with tempfile.TemporaryDirectory(dir=self.manager.root) as tmp:
                trust=Path(tmp)/'trust.json';atomic(trust,{package:trusted['key']})
                manifest=self.manager._call('inspect',path,trust)
            if manifest.get('id')!=package or manifest.get('digest')!=sha: raise ManagerError('work.identity','Package identity differs')
            if declaration is None: declaration=manifest.get('work');version=manifest.get('version')
            if not isinstance(declaration,dict) or manifest.get('work')!=declaration or manifest.get('version')!=version: raise ManagerError('work.declaration','Signed work declarations disagree')
            rows.append({'id':package,'author':author,'path':path,'sha256':sha,'version':version,'source':'本地作品导入'})
        if not rows or set(declaration.get('members',[]))!={x['id'] for x in rows}: raise ManagerError('work.incomplete','Select every declared work member')
        work={'id':declaration['id'],'version':version,'packages':[{'id':x['id'],'version':version,'sha256':x['sha256']} for x in rows]}
        return self.install(work,rows)

    @single_writer
    def uninstall(self, work_id):
        m=self.manager;state=m._state(); record=state.get('works',{}).get(work_id)
        if not record: raise ManagerError('work.missing','Work not installed')
        ids=self._validate(record['current'])
        if state.get('active'):
            lock=read(m.root/'generations'/state['active']/'lock.json',{})
            if ids.intersection(lock.get('order',[])): raise ManagerError('uninstall.active','Disable the entire work first')
        for other,row in state['installed'].items():
            if other in ids: continue
            with tempfile.TemporaryDirectory(dir=m.root) as tmp:
                trust=Path(tmp)/'trust.json';atomic(trust,{other:row['key']})
                manifest=m._call('inspect',m.root/'store'/(row['sha256']+'.p4mod'),trust)
            if ids.intersection(manifest.get('requires',{}).get('packages',{})): raise ManagerError('uninstall.required','Another package depends on the work',dependent=other)
        for name in ids: state['installed'].pop(name,None)
        del state['works'][work_id];atomic(m.root/'state.json',state)
        return {'removed':work_id,'retainedContent':True,'retainedUserData':True}

    @single_writer
    def rollback(self, work_id):
        m=self.manager;state=m._state(); record=state.get('works',{}).get(work_id)
        if not record or not record.get('previous'): raise ManagerError('work.rollback','No prior work version')
        old=record['previous']; current={p['id']:copy.deepcopy(state['installed'].get(p['id'])) for p in record['current']['packages']}
        entries=[]
        for p in old['work']['packages']:
            row=old['installed'].get(p['id'])
            if not row or row['sha256']!=p['sha256']: raise ManagerError('work.rollback','Prior member unavailable')
            entries.append({'id':p['id'],'author':row['author'],'version':row['version'],'sha256':row['sha256'], 'path':m.root/'store'/(row['sha256']+'.p4mod'),'source':row.get('source','')})
        m._install_batch(state,entries,approved_authors=[x['author'] for x in entries])
        if self._derive(state,{p['id'] for p in old['work']['packages']})['work'] != dict(old['work'],packages=sorted(old['work']['packages'],key=lambda p:p['id'])): raise ManagerError('work.declaration','Prior work declaration differs')
        atomic(m.root/'state.json',state)
        return copy.deepcopy(state['works'][work_id])

    def profile(self, profile, work_id, enabled):
        state=self.manager._state(); record=state.get('works',{}).get(work_id)
        if not record: raise ManagerError('work.missing','Work not installed')
        work=record['current']; ids=self._validate(work)
        for p in work['packages']:
            row=state['installed'].get(p['id'])
            if not row or row['sha256']!=p['sha256'] or row['version']!=p['version']: raise ManagerError('work.incomplete','Work member missing or changed')
        result=copy.deepcopy(profile)
        if not isinstance(result.get('enabled'),list): raise ManagerError('work.profile','Expected enabled list')
        result['enabled']=[p for p in result['enabled'] if p not in ids]
        if enabled: result['enabled'].extend(sorted(ids))
        else:
            for field in ('resources','resourceFamilies','providers','replacements'):
                if isinstance(result.get(field),dict): result[field]={k:v for k,v in result[field].items() if not isinstance(v,str) or v.split('/',1)[0] not in ids}
            if isinstance(result.get('hookOrder'),dict):
                for target,phases in list(result['hookOrder'].items()):
                    if target.split('/',1)[0] in ids:
                        del result['hookOrder'][target];continue
                    if not isinstance(phases,dict): continue
                    for phase,handlers in list(phases.items()):
                        if isinstance(handlers,list):
                            phases[phase]=[h for h in handlers if not isinstance(h,str) or h.split('/',1)[0] not in ids]
                            if not phases[phase]: del phases[phase]
                    if not phases: del result['hookOrder'][target]
            if isinstance(result.get('settings'),dict):
                for p in ids: result['settings'].pop(p,None)
        return result
