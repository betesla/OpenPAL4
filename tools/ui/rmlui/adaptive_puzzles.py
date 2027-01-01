"""HD puzzle boards with live overlay sprites and the original game grid."""
import hashlib
import xml.etree.ElementTree as ET

from adaptive_menu import skin
from adaptive_pages import PageImages, placement


def _tile(images, name, image, source):
    member = f'skins/puzzle-{name}.tga'
    path = images.output / member
    image.save(path)
    images.members[member] = dict(file=member, source=source,
                                  sha256=hashlib.sha256(path.read_bytes()).hexdigest())


def build_puzzles(output, ui):
    images = PageImages(ui, output)
    for layout, panel in [('jigsawWindow', 'pingtudi'), ('puzzleWindow', 'Frame')]:
        path = output / 'layouts' / (layout + '.rml')
        doc = ET.parse(path)
        canvas = doc.find(".//*[@id='canvas']")
        canvas.set('class', 'viewport-canvas')
        windows = {w.attrib['Name']: w for w in ET.parse(ui / 'layouts' / (layout+'.xml')).iter('Window')}
        nodes = {e.attrib['data-name']: e for e in canvas.iter() if 'data-name' in e.attrib}
        for key in ('Root', 'Bg'):
            nodes[key].set('style', 'left:0;top:0;width:100%;height:100%;')
            nodes[key].set('data-layout-owned', 'left top width height')
        # Frame-local offsets are shared by the pointer, board and labels.
        # Preserve the authored vertical offset from the centre on tall screens.
        nodes[panel].set('style', placement(windows[panel], center_vertical=True))
        # The HD sheet has a few pixels of neighbouring artwork at the
        # edge of the jigsaw veil. Stretch only the solid interior colour.
        bg = nodes['Bg']
        ref = windows['Bg'].find("Property[@Name='Image']").get('Value')
        _, _, tile = images.crop(ref)
        color = bytes(tile.getpixel((tile.width // 2, tile.height // 2))).hex()
        bg.set('style', bg.get('style') + f'background-color:#{color};')
        for sprite in bg.findall('img'):
            bg.remove(sprite)
        for key in (panel, 'BtnClose'):
            skin(nodes[key], windows[key], images)
        # Bounds of the inset counter panel in each HD board.
        left, top, width = (27, 453, 124) if panel == 'pingtudi' else (22, 508, 166)
        nodes['StaticStep'].set('style', f'left:{left}dp;top:{top}dp;width:{width}dp;height:26dp;')
        doc.write(path, encoding='utf-8')

    # UiPropertyGrid chooses the face, highlight and exit markers at run time.
    pieces = [c+'1' for c in 'abcdefghij']
    pieces += ['shang','xia','zuo','you','xuanzhekuang2','xuanzhekuang3']
    pieces += [key+s for key in ('fangxiao','fang','shu','heng') for s in ('','2','3')]
    for sheet, names in [('youshang0', pieces), ('zi0', ['gamewin','gamelose'])]:
        for key in names:
            ref = f'set:{sheet} image:{key}'
            _, _, tile = images.crop(ref)
            _tile(images, f'{sheet}-{key}', tile, ref)
    return list(images.members.values())
