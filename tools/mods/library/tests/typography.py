"""Offline import check: user-provided font files only; emits no distribution."""
import argparse, io, json, hashlib, sys
from pathlib import Path
from fontTools.ttLib import TTFont
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'converters'))
from user_fonts import PREVIEW

def main():
    p=argparse.ArgumentParser()
    p.add_argument('kit',type=Path)
    args=p.parse_args()
    root=args.kit/'projects/local.typefaces'
    manifest=json.loads((root/'mod.json').read_bytes())
    profile=json.loads((args.kit/'settings-fragment.json').read_bytes())
    used=set()
    for key,name in profile['settings']['aither.dialogue_font'].items():
        member='stream/ui-fonts/'+name
        used.add(member)
        descriptor=json.loads((root/manifest['resources'][member]).read_bytes())
        data=bytearray()
        for code in descriptor['chunks']:
            block=(args.kit/'store'/code).read_bytes()
            if hashlib.sha256(block).hexdigest()!=code:raise ValueError("bad stream")
            data.extend(block)
        if len(data)!=descriptor['size'] or not name.startswith(hashlib.sha256(data).hexdigest()[:24]):
            raise ValueError("bad length or alias")
        with TTFont(io.BytesIO(data),fontNumber=0,lazy=True) as font:
            cmap=font.getBestCmap()
            coverage=sum(ord(c) in cmap for c in PREVIEW)
            print(key,name,font['name'].getDebugName(1),coverage,'/',len(PREVIEW))
            if not coverage:raise ValueError("sample lacks Chinese glyphs")
    if not used or used!=set(manifest['resources']):raise ValueError("unused or missing faces")
if __name__=='__main__':main()
