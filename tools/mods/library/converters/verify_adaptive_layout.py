"""Read only the signed-project metadata and layout instructions; not a player test."""
import argparse
import json
from pathlib import Path
from adaptive_layout import tree, ID, check
from adaptive_stage import PIN

def resolve(rect,w,h):
    check(w>0 and h>0 and len(rect)==16,'samples')
    unit=min(w/800,h/600)
    x=min(8,max(0,(w/unit-800)/267))
    y=min(4,max(0,(h/unit-600)/600))
    return [max(-16384 if i<2 else 0,min(16384,
                 rect[i]+min(x,1)*(rect[i+4]-rect[i])+max(x-1,0)*(rect[i+8]-rect[i+4])
                  +y*(rect[i+12]-rect[i]))) for i in range(4)]

def verify(base):
    project=base/ID
    check(tree(project)==PIN,'edition SHA')
    meta=json.loads((project/'mod.json').read_bytes())
    check(meta['version']=='0.1.2' and meta['origin']['version']=='0.1.1','edition')
    resources=meta['resources']
    read=lambda key:json.loads((project/resources[key]).read_bytes())
    doc=read('render/quality/viewport')
    pages=doc['pages'];images=doc['images']
    check(len(read('render/quality/atlas')['items'])==1513,'atlas')
    check(len(pages)==56 and doc['aspect']=='responsive' and len(images)==134,'metadata')
    for path,(x,y,w,h) in images:
        check('stream/'+path in resources and path.startswith('ui-atlas/'+ID+'/'),'missing source '+path)
        check(x>=0 and y>=0 and 0<w<=4096-x and 0<h<=4096-y and w*h<=8*1024*1024,'crop')
    clips=extra=count=0
    for page,rows in pages.items():
        names={r[0] for r in rows if not r[1]}
        check(len({r[0] for r in rows})==len(rows),page)
        for r in rows:
            count+=1
            name,anchor,box,skins=r[:4]
            check(all(v in range(len(images)) for v in skins.values()),name)
            if anchor:
                extra+=1
                check(anchor in names and set(skins)=={'normal'},name)
            if len(r)==5:
                clips+=1
                check(anchor,name)
            for sample in [box]+r[4:]:
                check(len(sample)==16 and all((0 if i%4>=2 else -16384)<=v<=16384 for i,v in enumerate(sample)),name)
                for w,h in [(800,600),(1920,1080),(3200,900),(900,1600),(1280,800)]:
                    solved=resolve(sample,w,h)
                    if 'btn' in name.lower() and not anchor:
                        check(min(solved[2:])>0,(page,name,w,h,solved))
    check((count,extra,clips)==(1829,626,264),'count')
    get=lambda page,name:next(r[2] for r in pages[page] if r[0]==name)
    for w,h in [(800,600),(1067,600),(1920,1080),(3200,900),(900,1600)]:
        unit=min(w/800,h/600)
        r=resolve(get('mainwindow','Root'),w,h)
        check(abs(r[2]-w/unit)<.01 and abs(r[3]-h/unit)<.01,'full root')
        x,y,bw,bh=resolve(get('mainwindow','BtnPicture'),w,h)
        check(abs(x+bw-r[2]+24)<.1 and abs(y+bh-r[3]+31)<.1,'anchored button')
        x,y,bw,bh=resolve(get('combatrolestate','BattleRight'),w,h)
        check(abs(x+bw-r[2])<.1 and abs(y+bh-r[3])<.1,'battle band')
    print('PASS responsive metadata',len(pages),count,extra,clips, len(images),'five shapes')
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage',type=Path)
    verify(parser.parse_args().stage)
