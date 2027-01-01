"""Re-sign verified historical P8 ports with explicit signed source credits.

No original archive is changed. Never executes a package VM or an RW DLL.
"""
import argparse,hashlib,json,struct,subprocess,sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
MODS=HERE.parents[1]
REPO=HERE.parents[3]
sys.path.insert(0,str(MODS))
from build import archive, sign
from assemble import MAP, inspect, read, sha, call

FIELDS={'author','name','origin','legacyPortSourceVersion','legacyPortResourceSourceVersion'}

def recredit(manifest,work,origin):
    # Refuse replacing existing claims, even if they happen to look similar.
    if FIELDS.intersection(manifest):raise ValueError('Package already has author/credit metadata; inspect manually')
    result=dict(manifest)
    result['author']=origin['author'];result['name']=origin['name']
    result['origin']={k:origin[k] for k in ('id','version','author','name','feed','sha256','sourceKey')}
    result['origin']['kind']='registered-rw-release-not-vk-signature'
    result['legacyPortSourceVersion']=work.get('portSourceVersion',work['sourceVersion'])
    if work.get('resourceSourceVersion'):
        result['legacyPortResourceSourceVersion']=work['resourceSourceVersion']
    return result

def members(data):
    if len(data)<76 or data[:8]!=b'P4MOD1\r\n':raise ValueError('Bad verified archive format')
    count,=struct.unpack_from('<I',data,8);pos=12;files={}
    if count>4096:raise ValueError('Too many members')
    for _ in range(count):
        if pos+8>len(data)-64:raise ValueError('Truncated table')
        n,size=struct.unpack_from('<II',data,pos);pos+=8
        if not n or pos+n+size>len(data)-64:raise ValueError('Truncated member')
        name=data[pos:pos+n].decode('ascii');pos+=n
        if name in files:raise ValueError('Duplicate member')
        files[name]=data[pos:pos+size];pos+=size
    if pos!=len(data)-64 or 'mod.json' not in files:raise ValueError('Invalid archive boundary')
    return files

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('host','source','key','output'):p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--allow-new-signer',action='store_true',help='Acknowledge new trust identity and private-save isolation')
    a=p.parse_args();source=a.source.resolve(strict=True);key=a.key.resolve(strict=True);out=a.output.resolve()
    if (out.exists() or out.is_relative_to(REPO) or out.is_relative_to(source) or source.is_relative_to(out)
        or key.is_relative_to(out) or a.host.resolve().is_relative_to(out)):raise ValueError('Output must be new, external and separate from inputs')
    registry=read(HERE.parent/'sources.json')['entries'];info=inspect(a.host,source,registry)
    public=sign('public',key).decode('ascii').strip();old=read(source/'trust.json')
    changed=[w['package'] for w in MAP['works'] if old[w['package']]!=public]
    if changed and not a.allow_new_signer:raise ValueError('Signing key differs from original; explicit --allow-new-signer required (save identities change)')
    # Work in a new directory. A failure leaves only an unpublished, incomplete
    # candidate with no receipt; never touch the source or existing outputs.
    out.mkdir(parents=True);lib=out/'library';lib.mkdir();trust={'pal4.base':old['pal4.base']};receipts={}
    base=source/'library/pal4.base.p4mod';(lib/base.name).write_bytes(base.read_bytes())
    if sha(lib/base.name)!=info['packages']['pal4.base']['sha256']:raise ValueError('Base copy mismatch')
    for work in MAP['works']:
        owner=work['package'];path=source/'library'/(owner+'.p4mod')
        # inspect() already verified signatures; verify bytes did not change.
        data=path.read_bytes()
        if hashlib.sha256(data).hexdigest()!=info['packages'][owner]['sha256']:raise ValueError('Input changed: '+owner)
        before=members(data);manifest=json.loads(before['mod.json']);row=dict(registry[work['source']]);row['id']=work['source']
        updated=recredit(manifest,work,row)
        after=dict(before);after['mod.json']=json.dumps(updated,ensure_ascii=False,sort_keys=True,separators=(',',':')).encode('utf8')
        candidate=archive(after,key);target=lib/(owner+'.p4mod');target.write_bytes(candidate);trust[owner]=public
        check=members(target.read_bytes())
        if set(check)!=set(before) or any(check[k]!=before[k] for k in before if k!='mod.json'):
            raise ValueError('Non-manifest payload changed: '+owner)
        if json.loads(check['mod.json'])!=updated:raise ValueError('Manifest mismatch: '+owner)
        receipts[owner]={'oldDigest':hashlib.sha256(data).hexdigest(),'newDigest':hashlib.sha256(candidate).hexdigest(),
                         'oldSigner':old[owner],'newSigner':public,'source':work['source'],
                         'legacyPortSourceVersion':updated['legacyPortSourceVersion'],
                         'unchangedMembers':len(before)-1}
    for name,value in (('trust.json',trust),('profile.json',info['profile'])):
        (out/name).write_text(json.dumps(value,ensure_ascii=False,separators=(',',':')),encoding='utf8')
    for owner,row in receipts.items():
        manifest=call(a.host,'inspect',lib/(owner+'.p4mod'),out/'trust.json')
        if manifest['digest']!=row['newDigest'] or manifest.get('legacyPortSourceVersion')!=row['legacyPortSourceVersion']:
            raise ValueError('Re-signed package verification failed: '+owner)
    plan=call(a.host,'plan',lib,out/'trust.json',out/'profile.json')
    if plan['streams']!=info['blocks']:raise ValueError('Re-signed stream descriptors changed')
    (out/'profile.lock').write_text(json.dumps(plan['lock'],ensure_ascii=False,separators=(',',':')),encoding='utf8')
    report={'packages':receipts,'oldLock':info['lockSha256'],'newLock':plan['lockSha256'],
            'signerChanged':bool(changed),'streams':len(plan['streams']),
            'scope':'signed metadata only; no VM execution, blocks, game or release'}
    (out/'receipt.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
    print(json.dumps({'ok':True,'output':str(out),'signerChanged':bool(changed),'lock':plan['lockSha256']}))
if __name__=='__main__':main()
