"""Build the HD combat wheel, retaining native action bindings and live type."""
import hashlib
import xml.etree.ElementTree as ET

from PIL import Image, ImageFont

from adaptive_menu import skin
from adaptive_pages import PageImages, placement


# Socket centres in the 324px HD panel, relative to each local button.
# They are not exactly the centres of the six hit rectangles.
_COMMANDS = {
    'BtnAttack':  ('击', 52, 52),
    'BtnMagic':   ('术', 52, 52),
    'BtnArticle': ('物', 52, 52),
    'BtnStunt':   ('技', 51, 52),
    'BtnDefend':  ('防', 52, 51),
    'BtnFlee':    ('逃', 52, 51),
}
_PLATES = {'hover': 'olHighlightImage', 'pressed': 'olPushedImage', 'disabled': 'olDisabledImage'}


def _plate(images, files, window, state):
    ref = window.find(f"Property[@Name='{_PLATES[state]}']").get('Value')
    key = ref.split(' image:')[-1]
    return combat_plate(images, files, key)


def combat_plate(images, files, key):
    if key not in files:
        raise ValueError(f'Missing blank combat command plate: {key}')
    path = files[key]
    member = f'skins/hd-command-{key}.tga'
    target = images.output / member
    with Image.open(path) as plate:
        plate.convert('RGBA').save(target)
    images.members[member] = dict(file=member, source=path.name,
                                  sha256=hashlib.sha256(target.read_bytes()).hexdigest())
    return '../' + member


def combat_label(content, font, char, cx, cy, size=30, width=30):
    # Offset the live unscaled glyph by its ink bearings. RmlUi centres
    # the ascender + descender box vertically inside the line height.
    mask, (x, y) = font.getmask2(char, mode='L', anchor='ls')
    left, top, right, bottom = mask.getbbox()
    ascent, descent = font.getmetrics()
    scale = size / font.size
    dx = (font.getlength(char) - left - right - 2*x) * scale / 2
    dy = (descent - ascent - top - bottom - 2*y) * scale / 2
    content.set('style', f'left:{cx/1.8-width/2+dx:.4f}dp;top:{cy/1.8-size/2+dy:.4f}dp;')
    content.text = char


# The stock 4-state ink palette and the 1.8x outline radii come from the
# approved wheel master. Both keyboard selection and pointer hover use gold.
_STYLE = """
#canvas .adaptive-combat-commands {
    left:80.5%; margin-left:-90dp; top:50%; margin-top:-148dp; width:180dp; height:173dp;
}
.adaptive-combat-commands .command-button .content {
    width:30dp; height:30dp; line-height:30dp; font-family:pal4-libian;
    font-size:30dp; font-weight:normal; text-align:center; white-space:pre;
    color:#fff799; font-effect:relative-outline(1.72 54 #060617);
}
.adaptive-combat-commands:not(:hover) .command-button.chosen:not(:disabled) .hover,
.adaptive-combat-commands .command-button:hover .hover { display:block; }
.adaptive-combat-commands:not(:hover) .command-button.chosen:not(:disabled) .content,
.adaptive-combat-commands .command-button:hover .content {
    margin-top:-2dp; color:#603913; font-effect:relative-outline(1.88 54 #fdc689);
}
.adaptive-combat-commands .command-button:active .hover { display:none; }
.adaptive-combat-commands .command-button:active .pressed { display:block; }
.adaptive-combat-commands .command-button:active .content {
    margin-top:2dp; color:#000100; font-effect:relative-outline(1.96 54 #fff300);
}
.adaptive-combat-commands .command-button:disabled .hover,
.adaptive-combat-commands .command-button:disabled .pressed { display:none; }
.adaptive-combat-commands .command-button:disabled .disabled { display:block; }
.adaptive-combat-commands .command-button:disabled .content {
    margin-top:0; color:#95b9c9; font-effect:relative-outline(1.88 54 #4f4f76);
}
"""


def build_combat_commands(output, ui, source, blanks):
    path = output / 'layouts/CombatActionConsoleWindow.rml'
    document = ET.parse(path)
    canvas = document.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = 'layouts/CombatActionConsoleWindow.xml'
    hd = {w.get('Name'): w for w in ET.parse(ui / layout).iter('Window')}
    stock = {w.get('Name'): w for w in ET.parse(source / layout).iter('Window')}
    images = PageImages(ui, output)
    folder = blanks.resolve().parent.parent / '08 战斗' / '指令转盘'
    files = {p.stem.rsplit('_', 1)[-1]: p for p in folder.glob('*.png')}
    font = ImageFont.truetype(str(output / 'fonts/pal4-libian.ttf'), 400)

    # BattleMenuX(width, 554, 180) places the wheel centre at 644/800.
    # TallGameplay retains y=152 on the vertically centred 600dp sheet.
    panel = nodes['StaticControlPanel']
    panel.set('class', panel.get('class') + ' adaptive-combat-commands')
    panel.set('data-layout-owned', 'left top width height image')
    skin(panel, hd['StaticControlPanel'], images)
    for name, label in _COMMANDS.items():
        if placement(hd[name]) != placement(stock[name]):
            raise ValueError(f'Unexpected combat command hit rectangle: {name}')
        node = nodes[name]
        node.set('class', 'widget button command-button')
        node.set('data-layout-owned', 'image text-style')
        # The base already contains all six normal discs and their leaves.
        # Use only the three transparent overlays, never the baked labels.
        for image in node.findall('img'):
            state = image.get('class').split()[-1]
            if state in _PLATES:
                image.set('src', _plate(images, files, hd[name], state))
            else:
                node.remove(image)
        combat_label(node.find("span[@class='content']"), font, *label)

    ET.SubElement(document.find('head'), 'style').text = _STYLE
    document.write(path, encoding='utf-8')
    return list(images.members.values())
