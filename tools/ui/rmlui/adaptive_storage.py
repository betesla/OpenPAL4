"""Native HD save-point overlay and in-menu save/load panel."""
import xml.etree.ElementTree as ET

from adaptive_pages import PageImages, bind_slot_art, bind_storage_skin, placement


def _bind_panel(document, windows, images, rules, *, embedded):
    panel = document.find(".//*[@data-name='SaveWindow0']")
    nodes = {e.get('data-name'): e for e in panel.iter() if e.get('data-name')}
    panel.set('class', panel.get('class') + ' slot-panel')
    for name, node in nodes.items():
        window = windows[name]
        # SlotList::SetPage reparents the ornament to the active button.
        # Do not reapply the original absolute position after that move.
        if name not in ('ImgDataMask', 'ImgSelectMask'):
            rect = placement(window)
            if embedded and node is panel:
                # adaptive_pages::Apply places the system list at P + 42.
                # TallGameplay keeps this whole group anchored at the top.
                rect += 'left:50%;margin-left:-358dp;'
            node.set('style', rect)
        bind_storage_skin(node, window, images)
    panel.set('data-layout-owned', 'left top width height')
    bind_slot_art(nodes, windows, images, rules, saving=True)


def bind_storage(document, ui, images, rules):
    """Attach both modes to SystemSetting's existing save controls."""
    layout = ET.parse(ui / 'layouts/SystemSetting.xml')
    windows = {e.get('Name'): e for e in layout.iter('Window')}
    _bind_panel(document, windows, images, rules, embedded=True)
    # The live SystemSetting capture places the ornament at (-28,-24)
    # relative to its button, offset from the title list's (-30,-25).
    rules.append('.slot-panel [data-name="ImgDataMask"] { margin-left:2dp; margin-top:1dp; }')


def build_save_page(output, ui):
    """The independent save-point popup has its own veil, heading and close button."""
    path = output / 'layouts/savewindow.rml'
    document = ET.parse(path)
    canvas = document.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    layout = ET.parse(ui / 'layouts/savewindow.xml')
    windows = {e.get('Name'): e for e in layout.iter('Window')}
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' fill-viewport adaptive-save')
    root.set('data-layout-owned', 'left top width height')
    for name in ('dise', 'youxia', 'BtnClose'):
        node = nodes[name]
        bind_storage_skin(node, windows[name], images)
        node.set('data-layout-owned', 'image left top width height')
    nodes['dise'].set('class', nodes['dise'].get('class') + ' fill-viewport')
    nodes['youxia'].set('style', 'left:auto;right:0;top:auto;bottom:0;width:86dp;height:102dp;')
    nodes['BtnClose'].set('style', placement(windows['BtnClose']))
    rules = []
    _bind_panel(document, windows, images, rules, embedded=False)

    # The 116x35 master has a 102x18 ink area. Keep live LiBian glyphs
    # at their natural aspect and use tracking for the extra horizontal space.
    title = '.adaptive-save .slot-list-heading'
    rules.append(f'{title} {{ font-family:pal4-libian; font-weight:normal; font-size:24dp; '
                 'letter-spacing:2.8dp; line-height:35dp; color:#37366d; }')
    for radius in range(1, 9):
        effect = (f'{title} {{ font-effect:glow({radius}px {4*radius}px 0px 0px #f0e3ffad), '
                  'relative-outline(1 24 #cad1ff), vertical-gradient(#6d5b93 #051144); }')
        rules.append(effect if radius == 1 else f'@media (min-resolution: {radius-.5}x) {{ {effect} }}')
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
