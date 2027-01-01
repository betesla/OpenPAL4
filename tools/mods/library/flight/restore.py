"""Build the VK edition strictly from the two verified 1.1.3 publications."""
import argparse,hashlib,importlib.util,json,sys,zipfile
from pathlib import Path
ID="beifeng7p.swordflight"
SOURCE="e2b56e69dd9cd46ec963ff7c176fd7ecb1861e06f24f291fc88715057fca5f70"
def need(ok,message):
    if not ok:raise ValueError(message)
def digest(data):return hashlib.sha256(data).hexdigest()
def write(path,value):path.write_bytes((json.dumps(value,ensure_ascii=False,indent=2)+"\n").encode())
def restore(source,out,library):
    sys.path.insert(0,str(library))
    from upstream import verify
    release=json.loads((library/'sources.json').read_bytes())['entries'][ID]
    package,=source.glob('*.p4mod.zip')
    sources,=source.glob('*-source.zip')
    need(digest(package.read_bytes())==release['sha256'] and digest(sources.read_bytes())==SOURCE,'archive mismatch')
    out.mkdir(parents=True,exist_ok=True)
    project=out/'projects'/ID
    data=project/'content'
    data.mkdir(parents=True,exist_ok=False)
    with zipfile.ZipFile(package) as z:
        raw=z.read('mod.json');sig=z.read('mod.sig')
        verify(raw,sig,release['sourceKey'])
        upstream=json.loads(raw)
        need(upstream['id']==ID and all(upstream[k]==release[k] for k in ('version','author')),'source drift')
        (out/'upstream.json').write_bytes(raw);(out/'upstream.sig').write_bytes(sig)
        files={row['path']:row for row in upstream['files']}
        for name in ('china.dem','nedo-flight.bin','NOTICES.txt','LICENSE','SIERRA-WATER-LICENSE.txt'):
            member='bin/'+name
            buf=z.read(member);row=files[member]
            need(len(buf)==row['size'] and digest(buf)==row['sha256'],name)
            if name.endswith('bin'):(data/'cloth.fp32').write_bytes(buf)
    tool=importlib.util.spec_from_file_location("p8",library.parent/'ports/p6/view/package.py')
    p8=importlib.util.module_from_spec(tool)
    tool.loader.exec_module(p8)
    resources,opts=p8.flight(data,source)
    with zipfile.ZipFile(sources) as z:
        for name in ('NEDO-APACHE-2.0.txt','NEDO-NOTICE.txt'):
            (data/name).write_bytes(z.read('src/tools/portable/seamless_flight/'+name))
            resources['notice/journey/'+name.lower()]='content/'+name
    resources['vfs/journey/cloth.fp32']='content/cloth.fp32'
    manifest=dict(format=1,id=ID,role='extension',hostApi='^1.0.0',name=release['name'],author=release['author'],
        homepage=upstream['homepage'],conflicts=upstream['conflicts'],resources=resources,
        description=upstream['description'].split('需 64')[0]+'VK 版：F 加速、退格切地图、Esc 跳过；手机点屏幕按钮。衣料按骨骼链分组求解。',
        origin=dict(id=ID,**{k:release[k] for k in ('version','author','sourceKey','sha256')}),
        settings={k:dict(type='int',default=d,min=a,max=b) for k,(d,a,b) in opts.items()})
    p8.direct(project,manifest,False)
    manifest.update(legacyPortVersion=manifest['version'],version='1.2.1')
    manifest["requires"]["capabilities"].extend(["vk.resource.overlay@1","vk.view.layers@1"])
    manifest['requires']['packages']={'pal4.base':'^1.0.0'}
    write(project/'mod.json',manifest)
    route=json.loads((data/'route.json').read_bytes())
    route['environment']=dict(trees=2700,cascades=70,cloth="journey/cloth.fp32")
    write(data/'route.json',route)
    ts=project/'src/main.ts'
    text=ts.read_text('utf8').split('function director(')[0]+Path(__file__).with_name("travel.ts").read_text("utf8")
    ts.write_bytes(text.replace('\r\n','\n').encode())
    files={p.relative_to(project).as_posix():digest(p.read_bytes()) for p in project.rglob('*') if p.is_file()}
    write(out/'receipt.json',dict(sha256=release['sha256'],source=SOURCE,files=files))
    print(ID,manifest['version'],digest(json.dumps(files,sort_keys=True).encode()))
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--library',type=Path,default=Path(__file__).resolve().parent.parent)
    p.add_argument('--source',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    args=p.parse_args()
    restore(args.source,args.out,args.library)
