"""Native battle party strip, shared portrait variants and live captions."""
import hashlib
from pathlib import Path
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_combat_main import bind_bitmap
from adaptive_menu import piece, repeat, skin
from adaptive_pages import PageImages, placement


_NAMES = {'tianhezi': '云天河', 'lingshazi': '韩菱纱', 'menlizi': '柳梦璃', 'murongzi': '慕容紫英'}
_PORTRAITS = ('zhandoutianhe', 'zhandoutianhe2', 'zhandoulinsha', 'zhandoulinsha2',
              'zhandoumengli', 'zhandoumengli2', 'zhandouziying')
# game/core/combat/status_icons.h
_STATUS = ('ding', 'feng', 'jing', 'mian', 'luan', 'kuang', 'shui', 'huo', 'lei',
           'fen', 'tu', 'jin', 'bi', 'jie', 'ying', 'ning', 'bi2', 'sheng', 'wu1',
           'fang1', 'su1', 'yun1', 'ling1', 'wu2', 'fang2', 'su2', 'yun2', 'ling2')


def _keys(source, sheet, names):
    atlas = ET.parse(source / f'imagesets/{sheet}_0.imageset')
    for name in names:
        sprite = atlas.find(f"Image[@Name='{name}']")
        if sprite is None:
            raise ValueError(f'Missing battle sprite: {sheet} / {name}')
        crop = '-'.join(sprite.get(k) for k in ('XPos', 'YPos', 'Width', 'Height'))
        yield name, f'{sheet}0-{crop}'


def _plate(images, folder, key):
    # Use the actual unprinted battle plates. No text removal or baked labels.
    files = list(folder.glob(f'*_{key}.png'))
    if len(files) != 1:
        raise ValueError(f'Expected one blank *_{key}.png in {folder}')
    member = f'skins/hd-combat-state-{key}.tga'
    path = images.output / member
    with Image.open(files[0]) as image:
        image.convert('RGBA').save(path)
    images.members[member] = dict(file=member, source=files[0].name,
                                  sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return '../' + member


def _master_rail(strip, images, master, head):
    # Use the same ornament and height as the 1921x92 sheet. The old
    # 145px repeat joins an open groove to a curl at a different height.
    # Split on the small oval axis and the centre of the diamond instead.
    with Image.open(master) as sheet:
        if sheet.size != (1295, 1214):
            raise ValueError('Unexpected combat edge master size')
        cap = sheet.crop((12, 902, 254, 1166)).convert('RGBA')
        leaf = sheet.crop((254, 902, 525, 1166)).convert('RGBA')
    def region(name, bitmap):
        member = f'skins/hd-combat-rail-{name}.tga'
        path = images.output / member
        bitmap.save(path)
        images.members[member] = dict(file=member, source=f'edges.png#{name}',
                                      sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        return '../' + member

    # Pack the matching halves in one sprite so the sampler never crosses
    # a texture edge in the middle of a highlight.
    flip = Image.Transpose.FLIP_LEFT_RIGHT
    motif = Image.new('RGBA', (leaf.width * 2, leaf.height))
    motif.paste(leaf)
    motif.paste(leaf.transpose(flip), (leaf.width, 0))
    strip.set('style', 'left:0;bottom:0;width:100%;height:51.1111111dp;')
    cap_width = cap.width * 51.1111111 / cap.height
    pitch = motif.width * 51.1111111 / motif.height
    rules = [
        '.combat-rail .rail-row { display:none; position:absolute; left:0;top:0;width:100%;height:100%; }',
        '.combat-rail img { height:100%; min-width:0; pointer-events:none; }',
        f'.combat-rail .rail-cap {{ width:{cap_width:.6f}dp; flex-shrink:0; }}',
        '.combat-rail .rail-motif { width:0; flex-grow:1; }',
        '.combat-rail .rail-extra { display:none; }',
    ]
    # Whole motifs across the available width. Never truncate the last
    # one at the right cap. Narrow viewports have an 800dp minimum width.
    classes = []
    for n in range(1, 41):
        cls = 'rail-motif'
        threshold = 2 * cap_width + (n - .5) * pitch
        if threshold > 800:
            cls += f' rail-extra rail-{n}'
            rules.append(f'@media (min-aspect-ratio: {round(threshold*10)}/6000) {{ '
                         f'.combat-rail .rail-{n} {{ display:block; }} }}')
        classes.append(cls)

    # Packed UI sprites use bilinear sampling. Pre-filter this very thin
    # ornament from the full master for each density to avoid shimmering.
    previous = None
    for minimum, height in ((0, 48), (1.15, 77), (1.8, 108), (2.6, 157), (3.5, 200), (4.5, 264)):
        def filtered(src):
            size = (round(src.width * height / src.height), height)
            return src.resize(size, Image.Resampling.LANCZOS)
        left = filtered(cap)
        name = f'rail-{height}px'
        row = ET.SubElement(strip, 'div', {'class': 'rail-row ' + name})
        if previous:
            rules.append(f'@media (min-resolution:{minimum}x) {{ .combat-rail .{previous} {{ display:none; }} '
                         f'.combat-rail .{name} {{ display:flex; }} }}')
        else:
            rules.append(f'.combat-rail .{name} {{ display:flex; }}')
        previous = name
        ET.SubElement(row, 'img', {'src': region(name+'-left', left), 'class': 'rail-cap'})
        tile = region(name+'-repeat', filtered(motif))
        for cls in classes:
            ET.SubElement(row, 'img', {'src': tile, 'class': cls})
        ET.SubElement(row, 'img', {'src': region(name+'-right', left.transpose(flip)), 'class': 'rail-cap'})
    ET.SubElement(head, 'style').text = '\n'.join(rules)


def _rail(root, hd, images, blanks, head):
    strip = ET.Element('div', {'class': 'widget combat-rail',
                               'style': 'left:0;bottom:0;width:100%;height:145dp;'})
    root.insert(0, strip)
    # An unpacked release can still be built without the layered archive.
    folder = Path(blanks).resolve()
    master = next((path for path in (folder / 'edges.png',
                   *(p / 'inventory/16-combat/draw/edges.png' for p in folder.parents)) if path.is_file()), None)
    if master:
        _master_rail(strip, images, master, head)
        return
    for name in ('BattleLeft', 'BattleRight'):
        piece(strip, hd[name], images, placement(hd[name]))
    repeat(strip, hd['BattleBand'], images,
           'left:50dp;right:50dp;bottom:0;width:auto;height:51.1111111dp;')


def build_combat_state(output, ui, source, blanks, *, simhei=False, lisu=False):
    path = output / 'layouts/CombatRoleState.rml'
    doc = ET.parse(path)
    canvas = doc.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    hd = {e.get('Name'): e for e in ET.parse(ui / 'layouts/CombatRoleState.xml').iter('Window')}
    images = PageImages(ui, output)
    folder = Path(blanks).resolve().parents[1] / '08 战斗/换人与状态'
    plates = {key: _plate(images, folder, key) for key in ('hkb', 'hklb', 'hkab', 'hklb4', 'touxiangkuang')}

    root, panel = nodes['Root'], nodes['PanelRoleState']
    root.set('data-layout-owned', 'left top width height')
    _rail(root, hd, images, blanks, doc.find('head'))
    panel.remove(panel.find('img'))
    panel.set('data-layout-owned', 'left top width height image')
    for sheet, names in (('gy', _PORTRAITS), ('kuang', _STATUS)):
        for key, crop in _keys(source, sheet, names):
            root.set('data-hud-' + crop, images.sprite(f'set:{sheet}0 image:{key}'))

    # Keep layout-owned geometry in RCSS. Session clears inline source
    # positions when applying legacy SetRectangle updates. Hidden cards
    # drop out of the flex line and the remaining cards keep 228dp pitch.
    rules = ['''
        #canvas [data-name="Root"] { left:0; top:0; width:100%; height:100%; }
        #canvas [data-name="PanelRoleState"] { left:0; top:auto; bottom:0; width:100%; height:145dp;
            display:flex; justify-content:center; align-items:flex-start; }
        #canvas .combat-card { position:relative; left:0; top:0; width:207dp; height:142dp;
            margin:0 10.5dp; flex-shrink:0; }
        .combat-stat, .combat-label, .combat-swap .content {
            position:absolute; text-align:center; white-space:pre; pointer-events:none; z-index:2;
        }
        .combat-stat { left:87.5dp; width:22dp; height:22dp; line-height:22dp;
            font-family:STAT_FONT; font-size:15dp; color:#060b13; font-effect:relative-outline(1.05 27 #eaffff); }
        .combat-swap .content { font-family:SWAP_FONT; font-size:15.5dp; line-height:20dp;
            color:#092153; font-effect:relative-outline(1.65 28 #eeffff); }
        .combat-swap:hover .content, .combat-swap:focus .content, .combat-swap.chosen .content {
            color:#803508; font-effect:relative-outline(1.65 28 #fff9c3); }
        .combat-swap:active .content { color:#07186a; font-effect:relative-outline(1.65 28 #abe9ff); }
        .combat-swap:disabled .content { color:#405542; font-effect:relative-outline(1.65 28 #afc8b8); }
        .hud-text .combat-label { left:0; top:7.125dp; width:100%; height:100%; display:none;
            font-family:pal4-libian; font-size:15dp; line-height:14.25dp; color:#fcffff;
            font-effect:relative-outline(0.28 54 #9affff); }
        .hud-text .combat-label.long-name { top:0; }
    '''.replace('STAT_FONT', 'pal4-simhei' if simhei else 'pal4-system')
       .replace('SWAP_FONT', 'pal4-lisu' if lisu else 'pal4-libian')]
    captions = list(_keys(source, 'zi', _NAMES))
    for key, crop in captions:
        rules.append(f'.hud-text[data-hud-image="{crop}"] .{key} {{ display:block; }}')

    for slot, box in enumerate(('zhangdoukuang', 'zhangdoukuang2', 'touxiangkuang3'), 1):
        frame = nodes[f'ImageFrame{slot}']
        frame.set('data-layout-owned', 'left top width height')
        frame.set('class', frame.get('class') + ' combat-card')
        meters = nodes[box]
        meters.find('img').set('src', plates['touxiangkuang'])
        for i, (stat, label) in enumerate(zip(('Hp', 'Rage', 'Mp'), '精气神')):
            ET.SubElement(meters, 'span', {'class': 'combat-stat', 'style': f'top:{i*23+0.5}dp;'}).text = label
            bind_bitmap(nodes[f'StaticRole{stat}{slot}'], images, ui, source, 'Figures5')
        for stem in ('ImageRole', 'mingzikuang', 'ImageHp', 'ImageRage', 'ImageMp'):
            key = stem + str(slot)
            skin(nodes[key], hd[key], images)

        name = nodes[f'ImgName{slot}']
        name.set('class', name.get('class') + ' hud-text')
        for key, _ in captions:
            text = _NAMES[key]
            cls = 'combat-label ' + key + (' long-name' if len(text) > 3 else '')
            ET.SubElement(name, 'span', {'class': cls}).text = '\n'.join(text)

        button = nodes[f'BtnSubstitution{slot}']
        button.set('class', button.get('class') + ' combat-swap')
        button.set('data-layout-owned', 'image text-style')
        states = {'normal': 'hkb', 'hover': 'hklb', 'selected': 'hklb', 'pressed': 'hkab', 'disabled': 'hklb4'}
        for image in button.findall('img'):
            image.set('src', plates[states[image.get('class').split()[-1]]])
        button.find("span[@class='content']").text = '换人'
    ET.SubElement(doc.find('head'), 'style').text = '\n'.join(rules)
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
