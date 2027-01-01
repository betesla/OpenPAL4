"""Convert the verified author RW archive into four separately signed VK-ready projects.

Model families stay atomic: the actor bridge requires all files of a model from one owner.
No source assets or keys are stored in the worktree.
"""
import argparse, hashlib, json, re, stat, struct, zipfile, zlib
from pathlib import Path

MODELS = ('106', '107', '106j15', '106j16_j17')
EXPECTED = '9afe595694cc7d61cb0459c6cf33585063403bc566640f39b7391ded91180800'

def run(source, output):
    with source.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != EXPECTED:
            raise ValueError('Source does not match author feed 0.1.32 SHA-256')
    output.mkdir(parents=True, exist_ok=False)
    result = {}
    with zipfile.ZipFile(source) as archive:
        entries = archive.infolist()
        if len(entries) > 1024 or sum(x.file_size for x in entries) > 384 << 20: raise ValueError('ZIP limits exceeded')
        manifest = json.loads(archive.read('mod.json').decode('utf-8-sig'))
        if (manifest.get('id'), manifest.get('version')) != ('beifeng7p.lm107_tripo', '0.1.32'): raise ValueError('Unexpected author release')
        declared = {x['path'].lower(): (x['size'], x['sha256'].lower()) for x in manifest['files']}
        if len(declared) != len(manifest['files']): raise ValueError('Duplicate declared path')
        resources={model:{} for model in MODELS}; blobs={model:{} for model in MODELS}; seen=set()
        for item in entries:
            name=item.filename.lower()
            if name in ('mod.json','mod.sig'): continue
            if name in seen or not item.filename.isascii() or item.flag_bits & 1 or item.file_size>32<<20 or stat.S_IFMT(item.external_attr>>16) not in (0,stat.S_IFREG): raise ValueError('Unsafe ZIP member '+name)
            seen.add(name); parts=name.split('/')
            if len(parts)!=4 or parts[:2]!=['gamedata','palactor'] or parts[2] not in MODELS or not re.fullmatch(r'[a-z0-9_]+\.(dff|anm|png)',parts[3]): raise ValueError('Unsupported asset '+name)
            raw=archive.read(item); digest=hashlib.sha256(raw).hexdigest()
            if declared.get(name)!=(len(raw),digest): raise ValueError('Author manifest mismatch '+name)
            model=parts[2]; logical='actors/'+'/'.join(parts[1:]); blob='content/'+digest+'.p4z'
            resources[model][logical]=blob
            if blob not in blobs[model]: blobs[model][blob]=struct.pack('<4sI',b'P4Z1',len(raw))+zlib.compress(raw,9)
        if seen!=set(declared): raise ValueError('Missing or undeclared author assets')
        for model in MODELS:
            project=output/model;(project/'content').mkdir(parents=True)
            for name,data in blobs[model].items(): (project/name).write_bytes(data)
            for suffix in ('.dff','_shadow.dff'):
                if f'actors/palactor/{model}/{model}{suffix}' not in resources[model]: raise ValueError('Missing required DFF')
            package='local.lm107_'+model
            work=dict(id='local.lm107',name='柳梦璃 · 霁月流萤',members=['local.lm107_'+m for m in MODELS],families=['actors/palactor/'+m+'/' for m in MODELS])
            mod=dict(format=1,id=package,role='extension',version='0.1.32',hostApi='^1.0.0',resources=resources[model],work=work)
            (project/'mod.json').write_text(json.dumps(mod,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
            size=sum(len(x) for x in blobs[model].values())
            if size >= 63<<20: raise ValueError('Model exceeds package size budget: '+model)
            result[model]=dict(id=package,resources=len(resources[model]),packedBytes=size)
    (output/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
    print(json.dumps(result,indent=2))

if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('--source',type=Path,required=True);ap.add_argument('--output',type=Path,required=True);a=ap.parse_args();run(a.source,a.output)
