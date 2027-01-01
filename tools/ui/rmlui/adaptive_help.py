"""Compile the multi-aspect in-game help catalogue."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin
from adaptive_pages import PageImages, placement
from adaptive_property import bind_inventory_list


def _help_frame(node, window, images):
    # The 2x atlas keeps the same logical corners. The HD lower-right
    # frame is wider than stock, so retain the four stretchable edges.
    parts = ('TopLeft', 'TopRight', 'BottomLeft', 'BottomRight', 'Top', 'Bottom', 'Left', 'Right')
    for img, part in zip(node.iter('img'), parts, strict=True):
        prop = window.find(f"Property[@Name='ol{part}FrameImage']")
        img.set('src', images.sprite(prop.attrib['Value']))
    node.set('data-layout-owned', 'image')


def build_help(output, ui, source):
    path = output / 'layouts/HelpWindow.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    images = PageImages(ui, output)

    def windows(folder):
        return {w.get('Name'): w for w in ET.parse(folder / 'layouts/HelpWindow.xml').iter('Window')}

    hd, original = windows(ui), windows(source)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-help')
    root.set('data-layout-owned', 'left top width height')
    # The board, close ornament and list blocker are siblings. Apply their
    # authored 50% anchors within the same vertically centred 600dp sheet.
    rules = [
        '#canvas .adaptive-help { left:0; top:50%; margin-top:-300dp; width:100%; height:600dp; }',
        '.adaptive-help .frame-image { vertical-align:top; }',
    ]
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = hd[name]
        rect = placement(window)
        if window.find("Property[@Name='Visible'][@Value='False']") is not None:
            rect += 'display:none;'
        rules.append(f'.adaptive-help [data-name="{name}"] {{ {rect} }}')

        if name in ('List1', 'List2', 'EditInfo'):
            # The live list and rich-text controls measure rows and pointer
            # hits using the native XML. Only replace their image sources.
            if rect != placement(original[name]):
                raise ValueError(f'Unexpected HelpWindow control metrics: {name}')
            if name == 'EditInfo':
                for prop in window.findall('Property'):
                    key = prop.attrib['Name']
                    if key.startswith('olxVertScrollbar') and prop.attrib['Value'].startswith('set:MultiList0 '):
                        part = key.removeprefix('olxVertScrollbar').removeprefix('x')
                        node.set('data-bar-' + part.lower(), images.sprite(prop.attrib['Value']))
            else:
                bind_inventory_list(node, window, images)
                node.set('data-skin-equipped', images.sprite('set:gy0 image:equiped'))
                for key in ('olHoverRowImage', 'olSelectionBrushImage'):
                    brush = window.find(f"Property[@Name='{key}']")
                    node.set('data-skin-' + key.lower(), images.sprite(brush.attrib['Value']))
        elif name == 'k11':
            _help_frame(node, window, images)
        elif node.find('img') is not None:
            skin(node, window, images)
            node.set('data-layout-owned', 'image')

    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
