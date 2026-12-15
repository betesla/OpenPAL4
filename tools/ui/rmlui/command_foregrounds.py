"""Rebuild battle command leaf overlays from the original UI sprite archive.

Input is a converted original-ui package containing source-map.json,
sprite-map.json and sprites/. The overlays preserve each control/state's own
leaf pixels; they are not inferred from a neighbouring button's artwork.
"""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
from PIL import Image

CONTROLS = {
    'article': ('BtnArticle', (0.62, 0.0, 1.0, 1.0)),
    'attack': ('BtnAttack', (0.0, 0.68, 0.29, 1.0)),
    'flee': ('BtnFlee', (0.0, 0.0, 0.42, 0.24)),
    'defend': ('BtnDefend', (0.30, 0.0, 0.80, 0.25)),
    'magic': ('BtnMagic', (0.0, 0.68, 1.0, 1.0)),
    'stunt': ('BtnStunt', (0.0, 0.68, 0.40, 1.0)),
}
STATES = ('normal', 'hover', 'pressed', 'disabled')

def make_overlay(source, box, scale=4):
    source = source.convert('RGBA').resize((source.width*scale, source.height*scale), Image.Resampling.LANCZOS)
    pixel = np.array(source); rgb = pixel[:, :, :3].astype(float)
    h, w = pixel.shape[:2]; yy, xx = np.mgrid[:h, :w]
    x, y = xx/(w-1), yy/(h-1)
    radius = np.sqrt(((x-.5)/.5)**2 + ((y-.5)/.5)**2)
    # Teal leaf pixels, including their antialiased edges. Geometry limits
    # exclude the lettering and the unrelated portions of the circular rim.
    teal = np.clip((rgb[:,:,1]-rgb[:,:,2]-2)/10, 0, 1) * np.clip((rgb[:,:,1]-rgb[:,:,0]-5)/15, 0, 1)
    region = (x >= box[0]) & (x <= box[2]) & (y >= box[1]) & (y <= box[3])
    mask = teal * np.clip((radius-.56)/.12, 0, 1) * region
    pixel[:,:,3] = np.round(pixel[:,:,3]*mask).astype('uint8')
    return Image.fromarray(pixel)

def rebuild(package, output):
    package, output = Path(package), Path(output)
    rows = json.loads((package/'source-map.json').read_text(encoding='utf8'))
    sprites = json.loads((package/'sprite-map.json').read_text(encoding='utf8'))
    output.mkdir(parents=True, exist_ok=True); records = []
    for name, (control, box) in CONTROLS.items():
        row = next(r for r in rows if r['layout']=='CombatActionConsoleWindow.xml' and r['name']==control)
        for state in STATES:
            ref = row['states'][state]; path = package/sprites[ref]['file'].removeprefix('../')
            with Image.open(path) as original: overlay = make_overlay(original, box)
            target = output/f'command-foreground-{name}-{state}.png'; overlay.save(target)
            records.append(dict(control=control, state=state, source=ref, source_sha256=hashlib.sha256(path.read_bytes()).hexdigest(), file=target.name, sha256=hashlib.sha256(target.read_bytes()).hexdigest(), bounds=overlay.getbbox()))
    (output/'command-foreground-provenance.json').write_text(json.dumps({'method':'Original state sprite leaf-color extraction, radial and control-region masks', 'entries':records}, ensure_ascii=False, indent=2)+'\n', encoding='utf8')
    return records

if __name__ == '__main__':
    parser=argparse.ArgumentParser(); parser.add_argument('--package', required=True); parser.add_argument('--output', required=True)
    args=parser.parse_args(); print(f'Rebuilt {len(rebuild(args.package,args.output))} command foregrounds')
