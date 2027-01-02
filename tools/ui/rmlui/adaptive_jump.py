"""Native HD jump marker animation and bottom-centred charge gauge."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin
from adaptive_pages import PageImages, placement


def _marker(output, ui, images):
    path = output / 'layouts/portrait.rml'
    doc = ET.parse(path)
    window = ET.parse(ui / 'layouts/portrait.xml').find(".//Window[@Name='ImgJumpHint']")
    node = doc.find(".//*[@data-name='ImgJumpHint']")
    # Vulkan already projects into the actual viewport. Centre the 56dp
    # frame on that point once, retaining the authored vertical offset.
    node.set('style', 'margin-left:-28dp;width:56dp;height:42dp;pointer-events:none;')
    node.set('data-layout-owned', 'image width height')
    sequence = window.find("Property[@Name='SegImage']").get('Value')
    if sequence != node.get('data-sequence'):
        raise ValueError('Unexpected portrait jump marker sequence')
    frames = ET.parse(ui / 'sequence_images' / (sequence + '.seqimage'))
    layer = node.find("img[@class='sprite normal']")
    layer.tag = 'span'
    layer.attrib = {'class': 'sprite normal sequence-layer'}
    for frame in frames.iter('ImageFrame'):
        index = frame.get('Index')
        ref = f"set:{frame.get('Imageset')} image:{frame.get('Image')}"
        cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
        ET.SubElement(layer, 'img', {'class': cls, 'data-sequence-frame': index,
                                     'src': images.sprite(ref)})
    head = doc.find('head')
    if head.find("link[@href='../sequence_layers.rcss']") is None:
        ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    doc.write(path, encoding='utf-8')


def build_jump(output, ui):
    images = PageImages(ui, output)
    _marker(output, ui, images)
    path = output / 'layouts/JumpHintWindow.rml'
    doc = ET.parse(path)
    canvas = doc.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    for window in ET.parse(ui / 'layouts/JumpHintWindow.xml').iter('Window'):
        name = window.get('Name')
        node = nodes[name]
        if name in ('Root', 'zhujiemiantaoyue'):
            node.set('style', 'left:0;top:0;width:100%;height:100%;')
            node.set('data-layout-owned', 'left top width height')
        elif name == 'tiaoyuekuang':
            # The frame ends at y=577 in a 600dp reference viewport.
            node.set('style', 'left:50%;margin-left:-148dp;top:auto;bottom:23dp;width:296dp;height:23dp;')
        else:
            # ImgProgess is resized and moved by JumpProgressView while
            # charging. Keep it inside the original 262 x 16 energy strip.
            node.set('style', placement(window))
            node.set('data-layout-owned', 'image')
            skin(node, window, images)
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
