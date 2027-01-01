"""Compile the continuous HD dialogue strip and animated page indicator."""
import xml.etree.ElementTree as ET

from adaptive_menu import source_image
from adaptive_pages import PageImages, placement


def build_dialogue(output, ui, source):
    path = output / 'layouts/ScenarioDialog.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/ScenarioDialog.xml')
    images = PageImages(ui, output)

    # Keep the portrait, rich text and indicator in their original 800x600
    # parent space. TallGameplay pins that whole group to the lower edge.
    original = ET.parse(source / 'layouts/ScenarioDialog.xml')
    for name in ('Root', 'ScenarioDialog', 'EditDialog', 'ImgPortrait', 'ImgClick'):
        selector = f".//Window[@Name='{name}']"
        if placement(layout.find(selector)) != placement(original.find(selector)):
            raise ValueError(f'Unexpected ScenarioDialog template geometry: {name}')
    root = nodes['Root']
    root.set('data-layout-owned', 'left top width height')
    root.set('style', 'left:50%;margin-left:-400dp;top:auto;bottom:0;width:800dp;height:600dp;')

    # The HD layout extends the original 800x2 strip by 4000dp on each
    # side. Its fading end stays offscreen even when the speaker changes.
    panel = nodes['ScenarioDialog']
    panel.set('data-layout-owned', 'image')
    fill = layout.find(".//Window[@Name='AdaptiveDialogFill']")
    strip = panel.find("img[@class='sprite normal']")
    strip.set('data-name', 'AdaptiveDialogFill')
    strip.set('src', images.sprite(source_image(fill)))
    strip.set('style', 'left:-4000dp;width:8800dp;')

    # Session::AdvanceTime owns playback. Only replace the two frame images,
    # so paging, the 0.2 s cadence and the authored vertical bob stay intact.
    ET.SubElement(document.find('head'), 'link', type='text/rcss', href='../sequence_layers.rcss')
    click = nodes['ImgClick']
    sequence = 'sequence_images/' + click.attrib['data-sequence'] + '.seqimage'
    frames = ET.parse(ui / sequence).findall('ImageFrame')
    stock = ET.parse(source / sequence).findall('ImageFrame')
    def timing(items):
        return [(int(f.attrib['Index']), float(f.attrib['Duration'])) for f in items]

    if not frames or timing(frames) != timing(stock):
        raise ValueError('Dialogue indicator timing does not match the original sequence')
    layer = click.find("img[@class='sprite normal']")
    layer.tag = 'span'
    layer.attrib = {'class': 'sprite normal sequence-layer'}
    for frame in frames:
        index = frame.attrib['Index']
        ref = f"set:{frame.attrib['Imageset']} image:{frame.attrib['Image']}"
        cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
        ET.SubElement(layer, 'img', {'class': cls, 'data-sequence-frame': index, 'src': images.sprite(ref)})

    document.write(path, encoding='utf-8')
    return list(images.members.values())
