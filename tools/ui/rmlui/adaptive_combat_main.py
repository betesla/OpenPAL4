"""Compile the battle initiative rail, enemy count, joint prompt and hover card."""
import xml.etree.ElementTree as ET
from pathlib import PureWindowsPath

from PIL import Image

from adaptive_dialogs import _frame
from adaptive_menu import skin
from adaptive_pages import PageImages, placement


def _bitmap_sprites(images, ui, source, font):
    """Use HD glyphs only when they keep the source font's logical metrics."""
    filename = font + '.font'
    native = ET.parse(source / 'fonts' / filename).getroot()
    hd = ET.parse(ui / 'fonts' / filename).getroot()
    sheet = ET.parse(ui / 'fonts' / PureWindowsPath(hd.get('Filename')).name).getroot()
    key = sheet.get('Name')
    if key not in images.sheets:
        with Image.open(ui / 'fonts' / PureWindowsPath(sheet.get('Imagefile')).name) as image:
            images.sheets[key] = sheet, image.convert('RGBA')
    original = ET.parse(source / 'fonts' / PureWindowsPath(native.get('Filename')).name)
    ratio = int(hd.get('NativeHorzRes')) / int(native.get('NativeHorzRes'))
    if ratio * int(native.get('NativeVertRes')) != int(hd.get('NativeVertRes')):
        raise ValueError(f'Nonuniform battle font scale: {font}')
    # Figures5 shifts the entire sheet's baseline. Its relative ink offsets
    # stay identical once LayoutBitmapText adds the font's common baseline.
    def baseline(atlas):
        return max([0] + [-int(item.get('YOffset', '0')) for item in atlas.findall('Image')])

    old_base, new_base = baseline(original), baseline(sheet)
    sprites = {}
    for glyph in native.findall('Mapping'):
        code = glyph.get('Codepoint')
        item = hd.find(f"Mapping[@Codepoint='{code}']")
        old = original.find(f"Image[@Name='{glyph.get('Image')}']")
        new = sheet.find(f"Image[@Name='{item.get('Image')}']")
        if (any(int(old.get(k, '0')) * ratio != int(new.get(k, '0'))
                for k in ('Width', 'Height', 'XOffset')) or
                (old_base + int(old.get('YOffset', '0'))) * ratio != new_base + int(new.get('YOffset', '0'))):
            raise ValueError(f'Incompatible battle font glyph: {font}/{code}')
        sprites[code] = images.sprite(f"set:{key} image:{new.get('Name')}")
    return sprites


def bind_bitmap(node, images, ui, source, font):
    for code, path in _bitmap_sprites(images, ui, source, font).items():
        node.set('data-bitmap-' + code, path)


def _initiative_icons(root, images, source):
    # A single lookup table is shared by the nine original icons and any
    # guest icons cloned at runtime. The controller supplies original crops.
    stock = ET.parse(source / 'imagesets/zhangdouxiaotouxiang_0.imageset').getroot()
    atlas = PureWindowsPath(stock.get('Imagefile')).stem.lower()
    for sprite in stock.findall('Image'):
        crop = '-'.join(sprite.get(k) for k in ('XPos', 'YPos', 'Width', 'Height'))
        root.set(f'data-hud-{atlas}-{crop}',
                 images.sprite(f"set:{stock.get('Name')} image:{sprite.get('Name')}"))


def _joint_attack(node, images, ui, source):
    sequence = 'sequence_images/' + node.get('data-sequence') + '.seqimage'
    frames = ET.parse(ui / sequence).findall('ImageFrame')
    stock = ET.parse(source / sequence).findall('ImageFrame')
    if not frames or [f.attrib for f in frames] != [f.attrib for f in stock]:
        raise ValueError('Unexpected joint attack sequence')
    layer = node.find("img[@class='sprite normal']")
    layer.tag = 'span'
    layer.attrib = {'class': 'sprite normal sequence-layer'}
    for frame in frames:
        index = frame.get('Index')
        cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
        ref = f"set:{frame.get('Imageset')} image:{frame.get('Image')}"
        ET.SubElement(layer, 'img', {'class': cls, 'data-sequence-frame': index,
                                      'src': images.sprite(ref)})


def build_combat_main(output, ui, source):
    path = output / 'layouts/CombatMainWindow.rml'
    doc = ET.parse(path)
    canvas = doc.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/CombatMainWindow.xml')
    hd = {w.get('Name'): w for w in layout.iter('Window')}
    images = PageImages(ui, output)

    # The controller derives every moving icon from the rail's position
    # inside Root. Keep that shared parent, including during a live resize.
    root = nodes['Root']
    root.set('class', root.get('class') + ' fill-viewport')
    root.set('data-layout-owned', 'left top width height')
    _initiative_icons(root, images, source)
    head = doc.find('head')
    rules = []
    for name in ('StaticActionSequence', 'guai', 'guaishuliang', 'X'):
        rules.append(f'#canvas [data-name="{name}"] {{ {placement(hd[name])} }}')
    for name in ('StaticActionSequence', 'guai', 'X'):
        skin(nodes[name], hd[name], images)
        nodes[name].set('data-layout-owned', 'image')

    counter = hd['guaishuliang']
    # Floating numbers bypass RML and share RoleHpDec with the enemy count.
    # All four imagesets name the sign sprite "-", including the two "+" glyphs.
    counter_font = counter.find("Property[@Name='Font']").get('Value')
    for font in ('RoleHpDec', 'MonsterHpDec', 'HpInc', 'MpInc'):
        sprites = _bitmap_sprites(images, ui, source, font)
        for char in '0123456789' + ('+' if font.endswith('Inc') else '-'):
            code = str(ord(char))
            if sprites.get(code) != f"../skins/hd-{font}-{char if char.isdigit() else '-'}.tga":
                raise ValueError(f'Unexpected combat number mapping: {font}/{char}')
        if font == counter_font:
            for code, sprite_path in sprites.items():
                nodes['guaishuliang'].set('data-bitmap-' + code, sprite_path)
    if counter.find("Property[@Name='HorzFormatting'][@Value='HorzCentred']") is not None:
        nodes['guaishuliang'].set('data-bitmap-horizontal', '2')

    # The panel and its rich text are sized at runtime from the monster DB.
    # Only the nine background patches and initial origin are authored here.
    panel = nodes['PanelMonsterInfo']
    _frame(panel, hd['PanelMonsterInfo'], images, 11, 9)
    rules.append('#canvas [data-name="PanelMonsterInfo"] { left:207dp; top:240dp; }')

    _joint_attack(nodes['ImgJointAttackHint'], images, ui, source)
    ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    # TallGameplay centers the hint when the window is narrower than 4:3.
    # At exactly 4:3 the original artwork retains its authored 250dp top.
    hint = placement(hd['ImgJointAttackHint'])
    rules.append(f'#canvas [data-name="ImgJointAttackHint"] {{ {hint} top:50%; margin-top:-57dp; }}')
    rules.append('@media (min-aspect-ratio: 4/3) { #canvas [data-name="ImgJointAttackHint"] '
                 f'{{ {hint} }} }}')
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
