"""Offline check of released VK viewport projects and all stream members."""
import argparse,hashlib,io,json,sys
from pathlib import Path
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'converters'))
import viewport as cv

def load(file):return json.loads(file.read_bytes())
def verify(project,store):
    manifest=load(project/'mod.json')
    view=load(project/manifest['resources']['render/quality/viewport'])
    assert view['units']==600 and view['aspect'] in ('16:9','wide')
    pages=view['pages']; images=view['images']
    dimensions={}
    for key,path in manifest['resources'].items():
        if not key.startswith('stream/'):continue
        meta=load(project/path)
        data=bytearray()
        for digest in meta['chunks']:
            block=(store/digest).read_bytes()
            assert hashlib.sha256(block).hexdigest()==digest
            data.extend(block)
        assert len(data)==meta['size']
        with Image.open(io.BytesIO(data)) as png:
            dimensions[key[7:]]=png.size
            png.verify()
    for name,(x,y,w,h) in images:
        width,height=dimensions[name]
        assert 0<=x<x+w<=width<=4096 and 0<=y<y+h<=height<=4096 and w*h<=8<<20
    used=set()
    for page,entries in pages.items():
        assert page==page.lower() and len({r[0] for r in entries})==len(entries)
        for control,anchor,(x,y,w,h,p,q),skins in entries:
            assert 0<=w<=8192 and 0<=h<=8192 and abs(x)<=8192 and abs(y)<=8192 and abs(p)<=8 and abs(q)<=8
            assert not anchor or anchor!=control and set(skins)=={'normal'}
            used.update(skins.values())
    assert used==set(range(len(images)))
    print(manifest['id'],len(pages),sum(map(len,pages.values())),len(used),len(dimensions))
    return {page:[r[:3] for r in entries] for page,entries in pages.items()}

def main():
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('--library',type=Path,default=Path(__file__).resolve().parents[1])
    args=p.parse_args()
    plain=verify(args.library/'pal4plus.widescreen',args.folder/'store')
    assert len(plain)==31 and sum(map(len,plain.values()))==135
    docs=[verify(project,args.folder/'store') for _,project,_ in cv.projects(args.folder,load(args.library/'sources.json')['entries'])]
    normal,hd=docs
    assert set(normal)==set(hd) and len(normal)==61
    assert sum(normal[key]!=hd[key] for key in hd)==17
    assert [len([r for page in edition.values() for r in page if r[1]]) for edition in docs]==[22,87]
    print('OK: 17 page geometry differences, 22/87 decorative slices')

if __name__=='__main__':main()
