"""Second, metadata-only stage over an authenticated full adaptive_hd conversion.
Read named CEGUI layout and sprite data, never execute binaries, XML events or .init.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import shutil
import struct
import xml.etree.ElementTree as ET
from viewport import layout, projection, check, BLOCK

BASE='5a851bc61f2ddf0394260cf714f30376451ee1f87011484eee99c6285a815627'
ID='aither.adaptive_hd'
STATES={'normal':('olNormalImage','Image','olBackgroundImage','BackgroundImage','olClientBrushImage'),
        'hover':('olHighlightImage',),'pressed':('olPushedImage',),
        'disabled':('olDisabledImage',),'selected':('olSelectedImage',)}
# Authored design endpoints; three independent intervals: narrow, wide, tall.
SIZES=((800,600),(1067,600),(1334,600),(800,1200))

def save(f,obj):
    f.parent.mkdir(parents=True,exist_ok=True)
    f.write_bytes((json.dumps(obj,ensure_ascii=False,separators=(',',':'))+'\n').encode())

def tree(project):
    h=sha256()
    for f in sorted(project.rglob('*'),key=lambda f:f.relative_to(project).as_posix()):
        check(not f.is_symlink() and f.resolve().is_relative_to(project.resolve()),f)
        if f.is_file():
            check(f.stat().st_size<=2<<20,f)
            h.update(f.relative_to(project).as_posix().encode()+b'\0'+sha256(f.read_bytes()).digest())
    return h.hexdigest()

def box_values(props):
    a=list(map(float,re.findall(r'[-+]?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?',props['UnifiedAreaRect'])))
    check(len(a)==8 and all(math.isfinite(n) for n in a),a)
    return a

def solve(controls,stock,screen,classes,wide):
    # Resolve every parent before projecting to the actual (sometimes
    # reparented) Rml tree. Only derive anchors for authored fixed rectangles;
    # explicit relative coordinates always win.
    width,height=screen
    boxes={}
    for name,(parent,ref,props) in controls.items():
        src=controls[parent][1] if parent else (0,0,1067 if wide else 800,600)
        dst=boxes[parent] if parent else (0,0,width,height)
        values=box_values(props)
        box=[]
        for i in range(2):
            span=src[2+i]
            shift=dst[2+i]-span
            a,b=values[i*2:i*2+2];c,d=values[i*2+4:i*2+6]
            start=a*dst[2+i]+b
            end=c*dst[2+i]+d
            if not a and not c:
                size=end-start
                # Stock Rml has its own vertical minimap anchoring and
                # full-screen wrappers; retain them on non-4:3 displays.
                cls=classes.get(name,())
                if 'fill-viewport' in cls or (i==0 and 'fill-width' in cls) or (
                        span>=500 and abs(start)<=5 and abs(size-span)<=6):
                    end+=shift
                elif (i==1 and 'screen-bottom-left' in cls) or (i==0 and 'screen-right' in cls):
                    start+=shift;end+=shift
                elif not parent or (span>=500 and start>=0 and end<=span+4):
                    pin=0 if start<8 else 1 if span-end<8 else .5
                    start+=pin*shift;end+=pin*shift
            box.append((dst[i]+start,max(0,end-start)))
        rect=(box[0][0],box[1][0],box[0][1],box[1][1])
        if width==800 and wide and name in stock:
            # The stock authored narrow version carries the hit geometry, not
            # a horizontal squeeze of the 16:9 artwork.
            old=stock[name][1]
            rect=(old[0],rect[1],old[2],rect[3])
        boxes[name]=rect
    return boxes

def relative(rect,anchor):
    return [round(x,4) for x in (rect[0]-anchor[0],rect[1]-anchor[1],rect[2],rect[3])]

def images(folder):
    bank={}
    for f in sorted((folder/'imagesets').glob('*.imageset')):
        root=ET.parse(f).getroot()
        member=root.attrib['Imagefile'].replace('\\','/').lower().removeprefix('gamedata/ui/')
        check(re.fullmatch('imagesets/[a-z0-9_-]+[.]png',member),member)
        for x in root.findall('Image'):
            key='set:'+root.get('Name')+' image:'+x.get('Name')
            rect=tuple(int(x.get(s)) for s in ('XPos','YPos','Width','Height'))
            bank[key]=(member,rect)
    return bank

def state(props,fields):
    return next((props[k] for k in fields if props.get(k,'').startswith('set:')),None)

def generate(base,assets,out,stock,hd,sources,plan=False):
    project=base/ID
    check(tree(project)==BASE,'not verified full atlas project')
    meta=json.loads((project/'mod.json').read_bytes())
    resources=meta['resources']
    entry=json.loads(sources.read_bytes())['entries'][ID]
    check(meta['version']==entry['version']=='0.1.1' and meta['author']==entry['author'],entry)
    meta.update(version='0.1.2',origin=dict(id=ID,**{k:entry[k] for k in ('version','sha256','sourceKey','author','feed')}),
                description='原高清 UI 图集与作者布局，按窗口宽高重排，保留 VK 实际菜单操作。')
    meta['requires']['capabilities'].append('vk.ui.viewport@1')
    info=json.loads((project/resources['render/quality/atlas']).read_bytes())
    mapped={(m,tuple(r)):(name,tuple(c)) for m,r,name,c in info['items']}
    old,new=images(stock),images(hd)
    # Reuse the existing signed tiles for identical source images.
    lookup={new[k]:mapped[loc] for k,loc in old.items()}
    sprites=[];indices={};files={};pages={};audit={};missing=[];skipped=[]
    def reference(key):
        check(key in new,'unknown '+key)
        source=new[key]
        if source in lookup:
            loc=lookup[source]
        else:
            member,crop=source
            png=hd/member
            check(png.is_file() and not png.is_symlink() and png.resolve().is_relative_to(hd.resolve()),member)
            name='ui-atlas/'+ID+'/supplement-'+png.name
            files[png]=name
            loc=(name,crop)
        if loc not in indices:indices[loc]=len(sprites);sprites.append(loc)
        return indices[loc]
    for f in sorted((stock/'layouts').glob('*.xml')):
        g=hd/'layouts'/f.name
        if f.read_bytes()==g.read_bytes():continue
        page=f.stem.lower()
        rml=assets/'layouts'/(f.stem+'.rml')
        check(rml.is_file(),rml)
        stock_controls=layout(f)
        narrow=layout(g)
        alt=g.with_name(g.stem+'-kuan.xml')
        controls=layout(alt) if alt.is_file() else narrow
        root=next(iter(controls.values()))[1]
        wide=root[2]>=1065 or root[0]+root[2]>800
        nodes=projection(rml,stock_controls)
        classes={x.get('data-name',x.get('data-source-control')):x.get('class','').split()
                 for x in ET.parse(rml).iter() if x.get('data-name',x.get('data-source-control'))}
        solved=[solve(controls,narrow if alt.is_file() else stock_controls,s,classes,wide) for s in SIZES]
        rows=[]
        for name,(parent,rect,pr) in controls.items():
            extra=name not in nodes
            skins={}
            for mode,fields in STATES.items():
                if extra and mode!='normal':continue
                key=state(pr,fields)
                if not key:continue
                if not extra and name in stock_controls and state(stock_controls[name][2],fields)==key:continue
                skins[mode]=reference(key)
            if extra:
                anchor=parent
                while anchor and anchor not in nodes:anchor=controls[anchor][0]
                if not anchor or not skins or pr.get('Visible')=='False':
                    skipped.append([page,name,'no visible native sprite']);continue
                center=False
            else:
                anchor,center=nodes[name]
                check(not anchor or anchor in controls,(page,name,anchor))
            geometry=[];clip=[]
            for (w,h),boxes in zip(SIZES,solved):
                origin=boxes[anchor] if anchor else ((w-800)/2,(h-600)/2) if center else (0,0)
                geometry.extend(relative(boxes[name],origin))
                if extra and parent and pr.get('ClippedByParent','True')!='False':
                    clip.extend(relative(boxes[parent],origin))
            check(max(map(abs,geometry+clip))<=16384,(page,name,geometry,clip))
            rows.append([name,anchor if extra else '',geometry,skins]+([clip] if clip else []))
        check(rows,page)
        pages[page]=rows
        audit[page]=dict(xml=f.name,wide=alt.name if alt.is_file() else None,controls=len(controls),
                         mapped=len(rows),decorations=sum(bool(x[1]) for x in rows),clips=sum(len(x)==5 for x in rows))
    check(len(pages)==56 and sum(map(len,pages.values()))<=4096,'layout count')
    check(len(sprites)<=4096,'sprite count')
    doc=dict(format=1,aspect='responsive',units=600,pages=pages,images=sprites)
    stats=dict(pages=len(pages),placements=sum(map(len,pages.values())),images=len(sprites),
               supplemental=len(files),bytes=sum(f.stat().st_size for f in files))
    print(stats,flush=True)
    report=dict(stats=stats,layouts=audit,skipped=skipped,files={png.name:name for png,name in files.items()})
    if plan:
        out.mkdir(exist_ok=True,parents=True)
        save(out/'plan.json',report);save(out/'viewport.json',doc);return
    out.mkdir(exist_ok=False,parents=True)
    dest=out/ID
    shutil.copytree(project,dest)
    store=out/'store'
    store.mkdir()
    # Supplemental deltas only. No rewriting, copying or rehashing the old store.
    sizes={};added=set()
    for png,name in sorted(files.items(),key=lambda x:x[1]):
        chunks=[];size=png.stat().st_size
        check(0<size<=32<<20,png)
        with png.open('rb') as f:
            for pos in range(0,size,BLOCK):
                raw=f.read(BLOCK)
                check(len(raw)==min(BLOCK,size-pos),png)
                if not pos:
                    check(raw[:8]==b'\x89PNG\r\n\x1a\n' and raw[12:16]==b'IHDR',png)
                    w,h=struct.unpack('>II',raw[16:24])
                    check(0<w<=4096 and 0<h<=4096,png)
                    sizes[name]=(w,h)
                digest=sha256(raw).hexdigest();chunks.append(digest)
                if digest not in added:
                    (store/digest).write_bytes(raw);added.add(digest)
        file='content/supplement-'+png.stem+'.json'
        save(dest/file,dict(schema=1,size=size,chunkSize=BLOCK,chunks=chunks))
        resources['stream/'+name]=file
    for name,(x,y,w,h) in sprites:
        if name in sizes:check(x>=0 and y>=0 and w>0 and h>0 and x+w<=sizes[name][0] and y+h<=sizes[name][1],name)
    resources['render/quality/viewport']='content/viewport.json'
    save(dest/'content/viewport.json',doc)
    save(dest/'mod.json',meta)
    report.update(tree=tree(dest),blocks=len(added))
    save(out/'adaptive-report.json',report)
    print(report['tree'],len(added),'new blocks',flush=True)

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    for key in ('base','assets','out','stock','hd','sources'):
        cli.add_argument('--'+key,type=Path,required=True)
    cli.add_argument('--plan',action='store_true')
    generate(**vars(cli.parse_args()))
