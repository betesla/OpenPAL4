"""Compile the shared game-menu rails and controls from the adaptive UI."""
import xml.etree.ElementTree as ET
from copy import deepcopy

from adaptive_pages import PageImages, placement


_STATES = {'normal': 'olNormalImage', 'hover': 'olHighlightImage',
           'pressed': 'olPushedImage', 'selected': 'olSelectedImage', 'disabled': 'olDisabledImage'}


def source_image(window):
    for key in ('olNormalImage', 'olBackgroundImage'):
        prop = window.find(f"Property[@Name='{key}']")
        if prop is not None:
            return prop.get('Value')
    raise ValueError(f"Missing menu skin: {window.get('Name')}")


def skin(node, window, images):
    for img in node.findall('img'):
        state = img.get('class').split()[-1]
        prop = window.find(f"Property[@Name='{_STATES[state]}']")
        ref = prop.get('Value') if prop is not None else source_image(window)
        if not ref.startswith('set:OiramLook '):
            img.set('src', images.sprite(ref))


def piece(parent, window, images, style):
    return ET.SubElement(parent, 'img', src=images.sprite(source_image(window)),
                         style='position:absolute;pointer-events:none;' + style)


def repeat(parent, band, images, style, horizontal=True):
    strip = ET.SubElement(parent, 'div', {'class': 'widget', 'style': style + 'overflow:hidden;clip:always;'})
    for tile in band.findall('Window'):
        # Only the long axis repeats. The other covers the thickness of the rail.
        rect = tile.find("Property[@Name='UnifiedAreaRect']").get('Value')
        values = [float(pair.split(',')[1]) for pair in rect[2:-2].split('},{')]
        l, t, r, b = values
        rule = (f'left:{l:.9g}dp;top:0;width:{r-l:.9g}dp;height:100%;' if horizontal else
                f'left:0;top:{t:.9g}dp;width:100%;height:{b-t:.9g}dp;')
        piece(strip, tile, images, rule)


def build_menu(output, ui):
    images = PageImages(ui, output)
    for page in ('decorator', 'sysToolBar', 'frameToolbar', 'gameInfo'):
        path = output / 'layouts' / (page + '.rml')
        document = ET.parse(path)
        canvas = document.find(".//div[@id='canvas']")
        canvas.set('class', 'viewport-canvas')
        nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
        layout = ET.parse(ui / 'layouts' / (page + '.xml'))
        windows = {w.get('Name'): w for w in layout.iter('Window')}
        root = nodes['Frame' if page == 'gameInfo' else 'Root']
        root.set('data-layout-owned', 'left top width height')
        for name, node in nodes.items():
            if name not in ('sha', 'shang'):
                skin(node, windows[name], images)
            if node is not root:
                node.set('style', placement(windows[name]) if name not in ('shang','xiaanniu') else '')

        if page == 'decorator':
            root.set('class', 'widget fill-viewport')
            nodes['shang'][:] = []
            nodes['shang'].set('style','left:24dp;right:72dp;top:0;width:auto;height:3dp;')
            repeat(nodes['shang'], windows['TopBand'], images, 'left:0;top:0;width:100%;height:100%;')
            repeat(root, windows['TallGap'], images, 'left:0;top:584dp;bottom:16dp;width:24dp;height:auto;', False)
            # The SDL player instantiates only the toolbar and side panels.
            # RoleStateWindow already has its own upper-left flourish.
            decor = deepcopy(root)
            for child in list(decor):
                if child.get('data-name') == 'you':
                    decor.remove(child)
            for part in decor.iter():
                for attr in ('id','data-name','data-type','data-font','data-sequence','data-layout-owned'):
                    part.attrib.pop(attr, None)
            # Preserve the base left strip dimensions after removing source selectors.
            decor.set('style','left:0;top:0;width:100%;height:100%;')
        elif page == 'sysToolBar':
            root.set('class', 'widget fill-viewport')
            root.insert(0, decor)
            base = nodes['xiaanniu']
            base.set('style', 'left:0;top:auto;bottom:0;width:100%;height:600dp;')
            piece(base, windows['MenuLeft'], images, 'left:0;bottom:0;width:31.666667dp;height:20dp;')
            repeat(base, windows['MenuBand'], images, 'left:31.666667dp;right:0;bottom:0;width:auto;height:20dp;')
            row = ET.SubElement(root, 'div', {'class': 'widget hd-menu-row'})
            for button in root.findall('button'):
                root.remove(button)
                row.append(button)
            # The 105dp sidebar has 30dp transparent padding. The toolbar
            # centers in W-75 and stops expanding when W reaches 920dp.
            ET.SubElement(document.find('head'), 'style').text = """
.hd-menu-row { left:-37.5dp;bottom:0;width:100%;height:600dp; }
@media (min-aspect-ratio: 23/15) {
    .hd-menu-row { left:50%;margin-left:-497.5dp;width:920dp; }
}"""
        elif page == 'frameToolbar':
            # Match the upstream decoration document. Auto stacking lets a
            # focused close button raise the entire rail over the categories.
            document.find('body').set('class', 'system-frame-background')
            ET.SubElement(document.find('head'), 'link', type='text/rcss', href='../system_frame.rcss')
            root.set('style','left:auto;right:0;top:165dp;bottom:0;width:105dp;height:auto;')
            sha = nodes['sha']
            for image in sha.findall('img'):
                sha.remove(image)
            root.remove(sha)
            piece(root, windows['TallTop'], images, placement(windows['TallTop']))
            # Replaced elements with height:auto keep the sprite's intrinsic
            # ratio. Let a block resolve both anchors before sizing the image.
            gap = ET.SubElement(root, 'div', {'class': 'widget',
                                'style': 'left:0;top:320dp;bottom:115dp;width:105dp;height:auto;'})
            piece(gap, windows['TallGap'], images, 'left:0;top:0;width:100%;height:100%;')
            piece(root, windows['TallFoot'], images, placement(windows['TallFoot']))
            root.append(sha)
        else:
            root.set('style','left:auto;right:0;top:0;width:108dp;height:165dp;')
        document.write(path, encoding='utf-8')
    return list(images.members.values())
