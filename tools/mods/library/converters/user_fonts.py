"""Import user-selected faces into a separate, private, cross-platform stream pack.

No system paths in gameplay settings. This writes an unsigned source project;
assemble/sign it as a normal local pack, never as the original publisher.
"""
from pathlib import Path
import argparse, hashlib, json
from fontTools.ttLib import TTFont

BLOCK=4<<20
PREVIEW="云天河韩菱纱柳梦璃慕容紫英仙剑奇侠传确定取消，。！？"
def dump(path,doc):
    path.parent.mkdir(exist_ok=True,parents=True)
    path.write_bytes((json.dumps(doc,ensure_ascii=False,indent=2)+'\n').encode())

def import_fonts(out,files):
    root=out/'projects/local.typefaces'
    if root.exists():raise FileExistsError("Choose a new output folder")
    selected={}
    for field,path in files.items():
        if path is None:continue
        ext=path.suffix.lower()
        if ext not in ('.ttf','.ttc','.otf') or not 0<path.stat().st_size<=64<<20:
            raise ValueError("Expected a TTF, TTC or OTF up to 64 MiB")
        with TTFont(path,fontNumber=0,lazy=True) as font:
            cmap=font.getBestCmap()
            if not cmap:raise ValueError('Font has no Unicode map')
            missing=''.join(dict.fromkeys(c for c in PREVIEW if ord(c) not in cmap))
            if missing:print(f'{field}: stock fallback needed for {missing}')
        digest=hashlib.sha256(path.read_bytes()).hexdigest()
        selected[field]=(path,digest,ext)
    if not selected:raise ValueError("Select at least one face")
    store=out/'store'
    store.mkdir(parents=True,exist_ok=True)
    manifest=dict(format=1,id="local.typefaces",version="1.0.0",name="本地自选字体",author="Local",
                  hostApi="^1.0.0",role="extension",requires={"capabilities":["vk.resource.overlay@1"]},resources={})
    settings={}
    for field,(path,digest,ext) in selected.items():
        name=digest[:24]+ext
        settings[field]=name
        key='stream/ui-fonts/'+name
        if key in manifest['resources']:continue
        chunks=[];length=0;verify=hashlib.sha256()
        with path.open('rb') as stream:
            while block:=stream.read(BLOCK):
                code=hashlib.sha256(block).hexdigest()
                chunk=store/code
                if not chunk.exists():chunk.write_bytes(block)
                if chunk.is_symlink() or hashlib.sha256(chunk.read_bytes()).hexdigest()!=code:
                    raise ValueError("Bad font stream block")
                chunks.append(code)
                length+=len(block);verify.update(block)
        if verify.hexdigest()!=digest:raise ValueError("Input changed during import")
        member='content/'+name+'.json'
        dump(root/member,dict(schema=1,size=length,chunkSize=BLOCK,chunks=chunks))
        manifest['resources'][key]=member
    dump(root/'mod.json',manifest)
    dump(out/'settings-fragment.json',{"settings":{"aither.dialogue_font":settings}})
    return settings

def main():
    p=argparse.ArgumentParser()
    for name in ('dialogue','ui','bold'):p.add_argument('--'+name,type=Path)
    p.add_argument('--out',required=True,type=Path)
    args=p.parse_args()
    print(import_fonts(args.out,{'font_file':args.dialogue,'ui_font_file':args.ui,'bold_font_file':args.bold}))
if __name__=='__main__':main()
