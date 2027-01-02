"""Scene leader, gauges and movement buttons from the multi-aspect HUD."""
import xml.etree.ElementTree as ET

from adaptive_combat_main import bind_bitmap
from adaptive_menu import skin
from adaptive_pages import PageImages, placement


def bind_hud_sprites(node, images, source, names):
    """Map the controller's original zhujiemian0 crops to the HD atlas."""
    stock = ET.parse(source / 'imagesets/zhujiemian_0.imageset').getroot()
    for name in names:
        sprite = stock.find(f"Image[@Name='{name}']")
        if sprite is None:
            raise ValueError(f'Missing original HUD sprite: {name}')
        crop = '-'.join(str(int(sprite.get(k))) for k in ('XPos', 'YPos', 'Width', 'Height'))
        node.set('data-hud-' + crop, images.sprite('set:zhujiemian0 image:' + name))


def build_portrait(output, ui, source):
    path = output / 'layouts/portrait.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {n.get('data-name'): n for n in canvas.iter() if n.get('data-name')}
    layout = ET.parse(ui / 'layouts/portrait.xml')
    windows = {w.get('Name'): w for w in layout.iter('Window')}
    images = PageImages(ui, output)

    # Ignore the controller's legacy 800dp offset. The source rectangle API
    # still maps the physical, viewport-anchored buttons back to game space.
    for name in ('Root', 'zhujiemian'):
        node = nodes[name]
        node.set('class', node.get('class') + ' fill-viewport')
        node.set('data-layout-owned', 'left top width height')
    for name in ('youshang', 'xuecao', 'ImgHpMask', 'ImgRageMask', 'BtnSystem',
                 'BtnHelp', 'zoupaoanniudi', 'BtnRun', 'StaticTimer'):
        node = nodes[name]
        node.set('style', placement(windows[name]))
        if node.find('img') is not None:
            skin(node, windows[name], images)

    # Scene countdown uses the same red bitmap digits as the combat counter.
    # Keep the portrait's own placement and alignment.
    bind_bitmap(nodes['StaticTimer'], images, ui, source, 'RoleHpDec')

    # Preserve the final HD click order. The help corner overlaps the
    # portrait and must retain priority even after the portrait was pressed.
    panel = nodes['youshang']
    for z, name in enumerate(('xuecao', 'BtnSystem', 'BtnHelp')):
        node = nodes[name]
        panel.remove(node)
        panel.append(node)
        node.set('style', node.get('style') + f'z-index:{z};')

    # Names mirror UiIconCatalog categories 3–5, including model 102.
    bind_hud_sprites(nodes['BtnSystem'], images, source, (
        'touxianganniu' + key + variant
        for key in ('1', '2', '3', 'a1', 'b2', 'b3', 'c1', 'c2', 'c3', 'd1', 'd2', 'd3')
        for variant in (('',) if key.startswith('d') else ('', '_2'))))
    bind_hud_sprites(nodes['BtnRun'], images, source, (
        mode + state for mode in ('zou', 'pao', 'kuaipao') for state in ('', '2', '3')))
    for control, key in (('ImgHpMask', 'hp'), ('ImgRageMask', 'mp')):
        bind_hud_sprites(nodes[control], images, source, (key + str(i) for i in range(10)))
    document.write(path, encoding='utf-8')
    return list(images.members.values())
