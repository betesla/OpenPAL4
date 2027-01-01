"""Rebuild named RmlUi placements from an authenticated UI archive. No binary plugins loaded."""
import argparse, json, hashlib, re, subprocess, xml.etree.ElementTree as ET, zipfile
from pathlib import Path

EDITIONS={
    'aither.widescreen':'191d832c0abd2924942e2fd112e0e8c2053fdba9688dee7d6f8bdf0f7309540d',
    'aither.widescreen_hd_redrawn':'4513a0f7ee0dee9e92abdd9d1b2e476663bae6aa25259273cf7c531f159dddf3',
}
BLOCK=4<<20
TREES={
    'aither.widescreen':'9ffed35ed3e58fc085aa50b40f52f52e98fd57fee7342752cb22eda3d3069706',
    'aither.widescreen_hd_redrawn':'af17555e6e26330572a6e09dc8ed13c58b3084042317aeffe9552f01751e649c',
}

FIXED_VERSIONS={'aither.widescreen':'0.2.30','aither.widescreen_hd_redrawn':'2.0.15'}
# Signed conversion had added a 133.5-unit gutter to these already right-docked
# narrow roots. Reverse exactly these two changes to authenticate the source tree.
DOCKS={'frametoolbar':('Root',[1095.5,165.0,105.0,435.0,0,0]),
       'gameinfo':('Frame',[1092.5,0.0,108.0,165.0,0,0])}

def fix_docks(document,undo=False):
    import copy
    result=copy.deepcopy(document)
    for page,(name,original) in DOCKS.items():
        matches=[r for r in result['pages'][page] if r[0]==name and not r[1]]
        check(len(matches)==1,'unexpected dock entry '+page)
        expected=original.copy()
        if undo:expected[0]-=133.5
        check(matches[0][2]==expected,'unexpected dock geometry '+page)
        matches[0][2][0]+=133.5 if undo else -133.5
    return result

def canonical(document):
    return (json.dumps(document,ensure_ascii=False,separators=(',',':'))+'\n').encode()

def conversion_manifest(raw, name, item, *, undo=False):
    """Preserve a reversible source identity on a versioned conversion."""
    doc=json.loads(raw)
    check(canonical(doc)==raw,'noncanonical conversion manifest')
    check(doc.get('id')==name and all(doc.get(k)==item[k] for k in ('version','author','name')),
          'unexpected viewport manifest identity')
    origin=dict(id=name, **{k:item[k] for k in ('version','author','sha256','sourceKey')})
    if undo:
        check(doc.pop('origin',None)==origin,'conversion origin mismatch')
    else:
        check('origin' not in doc,'source already has origin')
        doc['origin']=origin
    return canonical(doc)

def projects(folder,upstream):
    for name,expected in TREES.items():
        item=upstream[name]
        check(EDITIONS[name]==item['sha256'],'unexpected viewport source')
        root=folder/'projects'/name
        check(root.resolve().is_relative_to(folder.resolve()) and not root.is_symlink(),'external viewport project')
        members=[]
        for path in sorted(root.rglob('*'),key=lambda p:p.relative_to(root).as_posix()):
            check(not path.is_symlink() and path.resolve().is_relative_to(root.resolve()),'external viewport member')
            if path.is_file():members.append((path.relative_to(root).as_posix(),path))
        def tree(restored=None):
            value=hashlib.sha256()
            overrides=restored or {}
            for rel,path in members:
                digest=hashlib.sha256(overrides[rel]).digest() if rel in overrides else bytes.fromhex(sha(path))
                value.update(rel.encode()+b'\0'+digest)
            return value.hexdigest()
        if tree()==expected:
            yield name,root,item
            continue
        viewport=root/'content/viewport.json';raw=viewport.read_bytes();doc=json.loads(raw)
        check(raw==canonical(doc),'noncanonical viewport')
        restored={'content/viewport.json':canonical(fix_docks(doc,undo=True)),
                  'mod.json':conversion_manifest((root/'mod.json').read_bytes(),name,item,undo=True)}
        check(tree(restored)==expected,'converted UI project differs from verified release')
        yield name,root,dict(item,portEdition={'version':FIXED_VERSIONS[name],'pins':{}})
def check(ok,message):
    if not ok:raise ValueError(message)

def sha(path):
    with path.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def write(path,doc):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes((json.dumps(doc,ensure_ascii=False,separators=(',',':'))+'\n').encode())

def source(args,code,info):
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, utils
    check(sha(args.archive)==info['sha256']==EDITIONS[code],"unexpected archive")
    folder=args.out/'private'/code
    folder.mkdir(parents=True)
    with zipfile.ZipFile(args.archive) as archive:
        doc=archive.read('mod.json')
        sig=archive.read('mod.sig')
        check(len(sig)==64,'invalid signature')
        key=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b'\x04'+bytes.fromhex(info['sourceKey']))
        key.verify(utils.encode_dss_signature(int.from_bytes(sig[:32],'big'),int.from_bytes(sig[32:],'big')),doc,ec.ECDSA(hashes.SHA256()))
        meta=json.loads(doc)
        check(meta['id']==code and all(meta[k]==info[k] for k in ('author','version','name')),'release mismatch')
        cpk=folder/'ui.cpk'
        for item in meta['files']:
            data=archive.read(item['path'])
            check(hashlib.sha256(data).hexdigest()==item['sha256'],'member mismatch')
            if item['path']=='gamedata/aither_widescreen.cpk':cpk.write_bytes(data)
            del data
    subprocess.run([str(args.tool),'unpack','--source-cpk',str(cpk),'--output-dir',str(folder/'data')],check=True,stdout=subprocess.DEVNULL)
    return folder/'data'

def right_docked(root):
    return 0 < root[2] < 800 and root[0] >= 800 and abs(root[0] + root[2] - 1067) <= 1

def layout(path):
    controls={}
    def walk(node,parent,size,offset):
        name=node.attrib['Name']
        props={x.attrib['Name']:x.get('Value','') for x in node.findall('Property')}
        v=list(map(float,re.findall(r'[-+]?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?',props.get('UnifiedAreaRect',''))))
        check(len(v)==8,(path,name,'missing unified rectangle'))
        l,t,r,b=(size[i%2]*v[2*i]+v[2*i+1] for i in range(4))
        box=(offset[0]+l,offset[1]+t,max(0,r-l),max(0,b-t))
        controls[name]=(parent,box,props)
        for child in node.findall('Window'):walk(child,name,box[2:],box[:2])
    walk(ET.parse(path).getroot().find('Window'),'',(800.,600.),(0.,0.))
    return controls

def projection(template,stock):
    # Authored RML may reparent or omit old windows. Model the converter's
    # explicit children and inherited subtrees, including centered wrappers.
    nodes={}
    def descend(name,wrapper):
        for child,(parent,*_) in stock.items():
            if parent==name:
                nodes[child]=(name,wrapper)
                descend(child,False)
    if not template.is_file():
        descend('',True)
        return nodes
    root=ET.parse(template).find('.//*[@id="canvas"]')
    def walk(n,anchor,center):
        cls=n.get('class','').split()
        if 'source-layer' in cls:anchor='';center=True
        name=n.get('data-name',n.get('data-source-control'))
        if name:
            nodes[name]=(anchor,center)
            if not len(n) and n.get('data-replace-content')!='true':descend(name,False)
            anchor=name;center=False
        for item in n:walk(item,anchor,center)
    walk(root,'','viewport-canvas' not in root.get('class','').split())
    return nodes

def indexes(folder):
    from PIL import Image
    bank={}
    for path in sorted((folder/'imagesets').glob('*.imageset')):
        doc=ET.parse(path).getroot()
        file=doc.attrib['Imagefile'].replace('\\','/').split('/')[-1].lower()
        check(re.fullmatch('[a-z0-9_-]+[.]png',file),file)
        png=folder/'imagesets'/file
        with Image.open(png) as im:
            width,height=im.size;im.verify()
        check(max(width,height)<=4096 and png.stat().st_size<=32<<20,file)
        for row in doc.findall('Image'):
            x,y,w,h=map(lambda k:int(row.attrib[k]),('XPos','YPos','Width','Height'))
            key='set:'+doc.attrib['Name']+' image:'+row.attrib['Name']
            check(0<=x and 0<=y and w*h>0 and x+w<=width and y+h<=height,key)
            bank[key]=(png,(x,y,w,h))
    return bank

def manifest(code,entry):
    doc={k:entry[k] for k in ('author','homepage','version','name','description')}
    doc.update(id=code,format=1,role="extension",hostApi="^1.0.0",
               requires={"capabilities":["vk.render.quality@1","vk.ui.viewport@1"]},
               resources={"render/quality/viewport":"content/viewport.json"})
    return doc

def convert(args,folder,entry):
    code=args.id
    project=args.out/'projects'/code
    store=args.out/'store'
    store.mkdir(parents=True,exist_ok=True)
    manifest_doc=manifest(code,entry)
    if code=='aither.widescreen':
        manifest_doc['settings']={'ui_nearest':{'type':'bool','default':False}}
    resources=manifest_doc['resources']
    atlas=indexes(folder)
    pages={};images=[];seen={};files={};unused=[];unknown=[]
    def reference(key):
        if key not in atlas:unknown.append(key);return None
        png,rect=atlas[key]
        if png not in files:
            data=png.read_bytes()
            path='ui-atlas/'+code+'/'+png.name.lower()
            chunks=[]
            for pos in range(0,len(data),BLOCK):
                block=data[pos:pos+BLOCK]
                h=hashlib.sha256(block).hexdigest()
                if not (store/h).exists():(store/h).write_bytes(block)
                check(sha(store/h)==h,h)
                chunks.append(h)
            descriptor='content/'+png.stem.lower()+'.json'
            write(project/descriptor,dict(schema=1,size=len(data),chunkSize=BLOCK,chunks=chunks))
            resources['stream/'+path]=descriptor
            files[png]=path
        location=(files[png],rect)
        if location not in seen:seen[location]=len(images);images.append(location)
        return seen[location]
    for original in sorted((args.stock/'layouts').glob('*.xml')):
        ident=original.stem.lower()
        filename='ScenarioDialog-kuan.xml' if ident=='scenariodialog' else original.name
        controls=layout(folder/'layouts'/filename)
        stock=layout(original)
        nodes=projection(args.assets/'layouts'/(original.stem+'.rml'),stock)
        root=next(iter(controls.values()))[1]
        wide=root[2]>=1065
        # Some original right-hand subwindows are narrow but already use the
        # 1067-wide coordinate space. A second centered gutter would hide them.
        rightDocked=right_docked(root)
        entries=[]
        for name,(parent,box,props) in controls.items():
            skins={}
            for state,fields in [('normal',['olNormalImage','Image','olBackgroundImage','BackgroundImage','olClientBrushImage']),
                                 ('hover',['olHighlightImage']),('pressed',['olPushedImage']),('disabled',['olDisabledImage']),('selected',['olSelectedImage'])]:
                image=next((props[k] for k in fields if props.get(k,'').startswith('set:')),None)
                if image:
                    idx=reference(image)
                    if idx is not None:skins[state]=idx
            under=''
            if name in nodes:
                anchor,center=nodes[name]
                if anchor and anchor not in controls:unused.append([ident,name,'foreign parent']);continue
            else:
                anchor=parent
                while anchor and anchor not in nodes:anchor=controls[anchor][0]
                if not anchor or 'normal' not in skins or props.get('Visible')=='False':
                    unused.append([ident,name,'missing RML control']);continue
                under=anchor;center=False;skins={'normal':skins['normal']}
            if not wide and not skins and name in stock and stock[name][1]==box:continue
            x,y,w,h=box
            if anchor:
                ax,ay=controls[anchor][1][:2]
                x-=ax;y-=ay
            elif center and wide:x-=133.5
            elif not center and not wide and not rightDocked and ident!='minimap':x+=133.5
            entries.append([name,under,[round(f,4) for f in (x,y,w,h,0,0)],skins])
        if entries:pages[ident]=entries
    view=dict(format=1,aspect='16:9',units=600,pages=pages,images=images)
    if 'settings' in manifest_doc:view['nearest']='ui_nearest'
    write(project/'content/viewport.json',view)
    (project/'mod.json').write_bytes(conversion_manifest(canonical(manifest_doc), code, entry))
    stats=dict(id=code,archive=entry['sha256'],pages=len(pages),placements=sum(map(len,pages.values())),
               inserts=sum(bool(row[1]) for rows in pages.values() for row in rows),images=len(images),atlases=len(files),
               unknown=sorted(set(unknown)),unused=unused,viewport=sha(project/'content/viewport.json'))
    write(args.out/(code+'.audit.json'),stats)
    print(code,{k:v if not isinstance(v,list) else len(v) for k,v in stats.items()})
    check(len(pages)>45 and stats['placements']>500 and len(images)>300,'partial conversion')

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--id',choices=EDITIONS,required=True)
    for name in ('out','archive','stock','assets','sources','tool'):p.add_argument('--'+name,required=True,type=Path)
    a=p.parse_args()
    entry=json.loads(a.sources.read_bytes())['entries'][a.id]
    convert(a,source(a,a.id,entry),entry)

if __name__=='__main__':main()
