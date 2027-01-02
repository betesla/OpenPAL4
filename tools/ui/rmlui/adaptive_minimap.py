"""Compile the exploration map using the multi-aspect HD frame and compass."""
import re
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_menu import skin, source_image
from adaptive_pages import PageImages
from adaptive_property import save_unprinted


def minimap_placement(window):
    # The virtual pad moves the header by setting top/left at runtime.
    # Express the XML offsets directly so no extra margins survive a move.
    rect = window.find("Property[@Name='UnifiedAreaRect']").get('Value')
    x, l, y, t, x2, r, y2, b = map(float, re.findall(r'-?\d+(?:\.\d+)?', rect))
    if any((x, y, x2, y2)) or r <= l or b <= t:
        raise ValueError('Unexpected minimap coordinates: ' + window.get('Name'))
    return f'left:{l:g}dp;top:{t:g}dp;width:{r-l:g}dp;height:{b-t:g}dp;'


def build_minimap(output, ui):
    path = output / 'layouts/minimap.rml'
    doc = ET.parse(path)
    canvas = doc.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {node.get('data-name'): node for node in canvas.iter() if node.get('data-name')}
    windows = {w.get('Name'): w for w in ET.parse(ui / 'layouts/minimap.xml').iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-minimap screen-bottom-left')
    root.set('data-layout-owned', 'left top width height')
    # Keep the vertical offsets in the stylesheet. The virtual pad temporarily
    # docks this same document at the top and removes its overrides on return.
    rules = []
    for name in ('zhujiemian', 'ImgMinimap', 'zhuoxia1', 'zuoxia1', 'StaticScene', 'BtnMinimap'):
        rules.append(f'.adaptive-minimap [data-name="{name}"] {{ {minimap_placement(windows[name])} }}')
    # Both the plaque and the live compass contain 北. When the virtual pad
    # mirrors the plaque, the baked glyph would show below the upright one.
    # Restore this small part of the base from the opposite undecorated rim.
    ref = source_image(windows['zuoxia1'])
    plaque = images.crop(ref)[2]
    if plaque.size != (458, 118):
        raise ValueError('Unexpected HD compass plaque')
    alpha = plaque.getchannel('A')
    plaque.paste(plaque.crop((48, 82, 85, 116)).transpose(Image.Transpose.FLIP_TOP_BOTTOM), (48, 0))
    plaque.putalpha(alpha)
    save_unprinted(images, ref, plaque)
    for name in ('zuoxia1', 'BtnMinimap'):
        skin(nodes[name], windows[name], images)
        nodes[name].set('data-layout-owned', 'image')

    # The 4x frame has the same logical corner sizes as the stock RML.
    # Keep its four stretchable strips separate so none of the corners warp.
    frame = nodes['ImgMinimap']
    parts = ('TopLeft', 'TopRight', 'BottomLeft', 'BottomRight', 'Top', 'Bottom', 'Left', 'Right')
    for img, part in zip(frame.iter('img'), parts, strict=True):
        prop = windows['ImgMinimap'].find(f"Property[@Name='ol{part}FrameImage']")
        img.set('src', images.sprite(prop.get('Value')))
    frame.set('data-layout-owned', 'image')
    rules.append('.adaptive-minimap .frame-image { vertical-align:top; }')
    rules.append('.adaptive-minimap [data-name="StaticScene"] .content { '
                 'line-height:16dp; white-space:pre; text-align:center; color:#fbffd8; }')
    ET.SubElement(doc.find('head'), 'style').text = '\n'.join(rules)
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
