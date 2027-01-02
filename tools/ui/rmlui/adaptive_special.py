"""Compile the multi-aspect field gauges and quick battle overlay."""
import re
import xml.etree.ElementTree as ET

from adaptive_menu import skin
from adaptive_pages import PageImages


def _panel(window):
    # Horizontal centring is authored by the multi-aspect layouts. Their
    # vertical offsets are relative to the centre of a 600dp gameplay area.
    rect = window.find("Property[@Name='UnifiedAreaRect']").attrib['Value']
    x, left, y, top, x2, right, y2, bottom = map(float, re.findall(r'-?\d+(?:\.\d+)?', rect))
    if x != .5 or x2 != x or y or y2 or left != -right or bottom <= top:
        raise ValueError(f'Unexpected special panel rectangle: {rect}')
    return (f'left:50%;margin-left:{left:g}dp;top:50%;margin-top:{top-300:g}dp;'
            f'width:{right-left:g}dp;height:{bottom-top:g}dp;')


def _sequence(node, window, images, ui):
    # Let the native playback clock select the HD frame, including after a
    # status window is hidden and opened again.
    name = window.find("Property[@Name='SegImage']").get('Value')
    path = name + '.seqimage'
    frames = ET.parse(ui / 'sequence_images' / path).findall('ImageFrame')
    stock = ET.parse(images.output / 'sequences' / path).findall('ImageFrame')
    if (node.get('data-sequence') != name or not frames or
            [f.attrib for f in frames] != [f.attrib for f in stock]):
        raise ValueError(f'Unexpected special window sequence: {name}')
    layer = node.find("img[@class='sprite normal']")
    layer.tag = 'span'
    layer.attrib = {'class': 'sprite normal sequence-layer'}
    for frame in frames:
        index = frame.attrib['Index']
        ref = f"set:{frame.attrib['Imageset']} image:{frame.attrib['Image']}"
        cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
        ET.SubElement(layer, 'img', {'class': cls, 'data-sequence-frame': index,
                                     'src': images.sprite(ref)})


def build_special(output, ui):
    images = PageImages(ui, output)
    for page in ('TemperatureWindow', 'ClickGameWindow', 'RepeatGameWindow', 'quickCombat'):
        path = output / 'layouts' / (page + '.rml')
        doc = ET.parse(path)
        canvas = doc.find(".//*[@id='canvas']")
        canvas.set('class', 'viewport-canvas')
        nodes = {n.get('data-name'): n for n in canvas.iter() if n.get('data-name')}
        layout = ET.parse(ui / 'layouts' / (page + '.xml'))
        root = nodes['Root']
        root.set('class', root.get('class') + ' fill-viewport')
        root.set('data-layout-owned', 'left top width height')

        # Keep the modal blocker full screen and retain all source parent
        # relationships. The game moves the pointers within these panels.
        for window in layout.find(".//Window[@Name='Root']").findall('Window'):
            nodes[window.attrib['Name']].set('style', _panel(window))

        for window in layout.iter('Window'):
            name = window.attrib['Name']
            node = nodes[name]
            if node.get('data-sequence'):
                _sequence(node, window, images, ui)
                ET.SubElement(doc.find('head'), 'link', type='text/rcss', href='../sequence_layers.rcss')
            elif name == 'ImgBar':
                # Keep the 266dp left frame full length. The game changes the
                # clipping parent, so the fill advances without stretching.
                source = window.find("Property[@Name='LeftFrameImage']").attrib['Value']
                node.find("./div[@class='frame']/img").set('src', images.sprite(source))
            else:
                skin(node, window, images)
        doc.write(path, encoding='utf-8')
    return list(images.members.values())
