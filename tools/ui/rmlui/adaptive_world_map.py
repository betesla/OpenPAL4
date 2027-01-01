"""HD WorldMap backdrop, destination controls and flying party."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin, source_image
from adaptive_pages import PageImages, placement


def _flight(marker, images, ui, source, rules):
    # The script selects a direction, while Session::AdvanceTime selects
    # the frame. Keep those two decisions independent during live flights.
    layer = marker.find("img[@class='sprite normal']")
    layer.tag = 'span'
    layer.attrib = {'class': 'sprite normal sequence-layer'}
    rules.append('.flight-art { position:absolute; left:0; top:0; width:100%; height:100%; display:none; }')
    slots = {}
    for direction in ('flya', 'flyb', 'flyc', 'flyd'):
        sequence = f'sequence_images/{direction}.seqimage'
        frames = ET.parse(ui / sequence).findall('ImageFrame')
        stock = ET.parse(source / sequence).findall('ImageFrame')
        if not frames or [f.attrib for f in frames] != [f.attrib for f in stock]:
            raise ValueError(f'Unexpected WorldMap flight sequence: {direction}')
        rules.append(f'[data-sequence="{direction}"] .flight-{direction} {{ display:block; }}')
        for frame in frames:
            index = frame.attrib['Index']
            if index not in slots:
                cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
                slots[index] = ET.SubElement(layer, 'span', {'class': cls, 'data-sequence-frame': index})
            ref = f"set:{frame.attrib['Imageset']} image:{frame.attrib['Image']}"
            ET.SubElement(slots[index], 'img', {'class': f'flight-art flight-{direction}',
                                                'src': images.sprite(ref)})


def build_world_map(output, ui, source):
    path = output / 'layouts/WorldMap.rml'
    doc = ET.parse(path)
    canvas = doc.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    images = PageImages(ui, output)
    hd = {w.get('Name'): w for w in ET.parse(ui / 'layouts/WorldMap.xml').iter('Window')}
    stock = {w.get('Name'): w for w in ET.parse(source / 'layouts/WorldMap.xml').iter('Window')}

    # Only the matte fills the viewport. Flight coordinates are fractions
    # of Root, so the map, destinations and party share that 4:3 parent.
    canvas.set('style', 'background-color:#000000;')
    root = nodes['Root']
    root.set('style', 'left:50%;top:50%;margin-left:-400dp;margin-top:-300dp;'
                      'width:800dp;height:600dp;')
    root.set('data-layout-owned', 'left top width height')
    # Resolve the native map region in the redrawn HD atlas. Its adjacent
    # strip holds flight frames. Never use the old 16:9 A8000 overlay.
    front = nodes['ditu']
    art = front.find("img[@class='sprite normal']")
    art.set('data-name', 'Window3')
    art.set('class', 'sprite normal world-map-art')
    art.set('src', images.sprite(source_image(stock['ditu'])))
    front.set('data-layout-owned', 'left top width height image')
    for i in range(1, 22):
        name = f'Btn{i}'
        # RelativePosition reads literal left/top values to compute the
        # flight path. Keep those coordinates and the original alpha hits.
        if placement(hd[name]) != placement(stock[name]):
            raise ValueError(f'Unexpected WorldMap destination position: {name}')
        skin(nodes[name], hd[name], images)

    marker = nodes['ImgRole']
    rules = []
    _flight(marker, images, ui, source, rules)
    head = doc.find('head')
    ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
