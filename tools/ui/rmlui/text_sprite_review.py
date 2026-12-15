"""Build a private original/text GPU review sheet in converted assets.

This optional document is evidence only and is not in the deployment manifest.
Each cell shows the original sprite on the left and live font text on the right.
"""
import argparse
import html
import json
from pathlib import Path
from project_paths import RMLUI_ASSETS
import xml.etree.ElementTree as ET


def generate(assets,group='poetry'):
    sprites=json.loads((assets/'sprite-map.json').read_text(encoding='utf-8'))
    labels={}
    for path in sorted((RMLUI_ASSETS/'layouts').glob('*.rml')):
        for label in ET.parse(path).iter('span'):
            reference=label.get('data-source-sprite')
            if reference and ('poetry-glyph' in label.get('class',''))==(group=='poetry'):
                labels[reference]=label
    cells=[]
    columns,cell_width=(8,100) if group=='poetry' else (2,400)
    for index,(reference,label) in enumerate(labels.items()):
        sprite=sprites[reference]
        width,height=(42,44) if group=='poetry' else sprite['size']
        gap=cell_width//2
        box=f'top:15dp;width:{width}dp;height:{height}dp;'
        live=ET.fromstring(ET.tostring(label,encoding='unicode'));live.set('style','left:'+str(gap+3)+'dp;'+box)
        cells.append(f'<div class="widget" style="left:{index%columns*cell_width}dp;top:{index//columns*82}dp;width:{cell_width}dp;height:80dp;">'
                     f'<img class="sprite" src="{html.escape(sprite["file"],quote=True)}" style="left:3dp;{box}" />'+
                     ET.tostring(live,encoding='unicode')+'</div>')
    document=('<rml><head><link type="text/rcss" href="../pal4.rcss" />'
              '<link type="text/rcss" href="../text_sprites.rcss" />'
              '<style>body {background-color:#454e50;} .widget {position:absolute;}</style>'
              '</head><body>'+''.join(cells)+'</body></rml>')
    (assets/'layouts/TextSpriteReview.rml').write_text(document,encoding='utf-8')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('assets',type=Path)
    parser.add_argument('--group',choices=['poetry','captions'],default='poetry')
    args=parser.parse_args();generate(args.assets,args.group)
