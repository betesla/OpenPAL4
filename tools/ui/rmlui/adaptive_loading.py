"""Compile the full-screen loading background and HD progress animation."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin, source_image
from adaptive_pages import PageImages, placement


def build_loading(output, ui, source):
    path = output / 'layouts/loading.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    images = PageImages(ui, output)
    hd = {w.get('Name'): w for w in ET.parse(ui / 'layouts/loading.xml').iter('Window')}

    # LoadingWindow measures ImgPoser and ImgMask against their original
    # 800dp and 298dp parents. Keep both scales independent of the backdrop.
    for original in ET.parse(source / 'layouts/loading.xml').iter('Window'):
        name = original.get('Name')
        if placement(original) != placement(hd[name]):
            raise ValueError(f'Unexpected loading geometry: {name}')
    root = nodes['Root']
    root.set('style', 'left:50%;top:50%;margin-left:-400dp;margin-top:-300dp;')
    root.set('data-layout-owned', 'left top width height')

    # The opaque HD layer replaces the identical 800dp image. Overscan
    # the viewport by 6dp so no previous scene is exposed on a resize.
    backdrop = ET.Element('div', {
        'data-name': 'AitherLoadingBackdrop', 'class': 'widget image',
        'style': 'left:-6dp;right:-6dp;top:-6dp;bottom:-6dp;'})
    canvas.insert(0, backdrop)
    image = nodes['ditu'].find("img[@class='sprite normal']")
    nodes['ditu'].remove(image)
    image.set('src', images.sprite(source_image(hd['AitherLoadingBackdrop'])))
    backdrop.append(image)
    for name in ('blanklightfull', 'ImgMask', 'blank'):
        skin(nodes[name], hd[name], images)

    # Keep the shared juaner playback clock. A normal img would be replaced
    # with the stock sprite on the first Session::AdvanceTime call.
    poser = nodes['ImgPoser']
    sequence = 'sequence_images/' + poser.attrib['data-sequence'] + '.seqimage'
    frames = ET.parse(ui / sequence).findall('ImageFrame')
    stock = ET.parse(source / sequence).findall('ImageFrame')
    if not frames or [f.attrib for f in frames] != [f.attrib for f in stock]:
        raise ValueError('Loading animation differs from the native sequence')
    layer = poser.find("img[@class='sprite normal']")
    layer.tag = 'span'
    layer.attrib = {'class': 'sprite normal sequence-layer'}
    for frame in frames:
        index = frame.attrib['Index']
        ref = f"set:{frame.attrib['Imageset']} image:{frame.attrib['Image']}"
        cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
        ET.SubElement(layer, 'img', {'class': cls, 'data-sequence-frame': index, 'src': images.sprite(ref)})
    ET.SubElement(document.find('head'), 'link', type='text/rcss', href='../sequence_layers.rcss')
    document.write(path, encoding='utf-8')
    return list(images.members.values())
