"""Compile the 0.1.3 picture gallery from the user's local UI package."""
import hashlib
import re
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops, ImageFilter

from adaptive_pages import PageImages, frame_layer, placement


def _grid():
    # Between 4:3 and 16:9, expand the five-column span from 617 to 781.
    # The physical tiles remain 116 by 87. Only their spacing changes.
    for ratio, span, growth in ((None, 617, 0), ('4/3', 617, 164 / (3200 / 3 - 800)),
                                ('16/9', 781, 0)):
        if ratio:
            yield f'@media (min-aspect-ratio: {ratio}) {{'
        for column in range(5):
            offset = column / 4 - .5
            slope = offset * growth
            margin = offset * (span - 116) - 58 - 800 * slope
            yield (f'.adaptive-pictures .picture-column-{column} {{ left:{50 + slope*100:.9g}%;'
                   f'margin-left:{margin:.9g}dp; }}')
        if ratio:
            yield '}'


def _store(images, key, image, source):
    member = f'skins/hd-gallery-{key}.tga'
    path = images.output / member
    image.save(path)
    images.members[member] = dict(file=member, source=source,
                                  sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return '../' + member


def _artwork(images, ui, node):
    # SetFileImage updates .normal with the database's original URI. Match
    # the file, not the list index, so navigation and fallback art stay live.
    node.insert(0, ET.Element('img', {'class': 'sprite normal'}))
    yield '.adaptive-pictures .picture-art { display:none;pointer-events:none;position:absolute; }'
    for index in range(1, 11):
        number = f'{index:02d}'
        source = f'picture/{number}.PNG'
        with Image.open(ui / source) as file:
            w, h = file.size
            src = _store(images, number, file.convert('RGBA'), source)
        ET.SubElement(node, 'img', {'class': 'picture-art picture-' + number, 'src': src,
                      'style': f'left:50%;top:50%;margin-left:{-w/2:g}dp;margin-top:{-h/2:g}dp;'
                               f'width:{w}dp;height:{h}dp;'})
        origin = f'.adaptive-pictures .normal[src^="pal4-ui:picture/{number}."]'
        yield f'{origin} {{ display:none; }}'
        yield f'{origin} ~ .picture-{number} {{ display:block; }}'


def _button_plate(images, folder, key):
    # Reproduce 07-gallery/masters.cjs up to its text compositing step.
    size = (424, 180)
    if key.endswith('no'):
        with Image.open(folder / 'drawings/buttons.png') as source:
            tile = source.convert('RGBA').crop((52, 73, 2080, 685)).resize((380, 144), Image.Resampling.LANCZOS)
        plate = Image.new('RGBA', size)
        plate.paste(tile, (24 if key.startswith('xia') else 20, 20))
    else:
        with Image.open(folder / f'base-{key[-1]}.png') as source:
            plate = source.convert('RGBA').resize(size, Image.Resampling.LANCZOS)
    with Image.open(folder / '1x' / (key + '.png')) as source:
        mask = source.convert('RGBA').getchannel('A').resize(size, Image.Resampling.BICUBIC)
    alpha = ImageChops.darker(plate.getchannel('A'), mask.filter(ImageFilter.GaussianBlur(1.4)))
    plate.putalpha(alpha.point(lambda a: 0 if a < 4 else a))
    return _store(images, key, plate, 'gallery/' + key)


def _labels():
    button = '.adaptive-pictures .gallery-page'
    yield (button + ' .content { font-family:pal4-libian;font-size:19dp;white-space:pre;'
           'top:0.5dp;line-height:45dp;text-align:center; }')
    yield '.adaptive-pictures [data-name="BtnLeft"] .content { left:-0.5dp; }'
    yield '.adaptive-pictures [data-name="BtnRight"] .content { left:0.5dp; }'
    yield button + ':active .content { transform:translateY(2dp); }'
    states = [
        ('', '402714', 'fff7ad', ''),
        (':hover', 'ea4807', 'fff18d', ', vertical-gradient(#ff8f0e #8a2312 #ea4807 0.5 1)'),
        (':active', 'e83f05', 'ffeb7e', ', vertical-gradient(#ff840a #7d1e11 #e83f05 0.5 1)'),
        (':disabled', '54626f', 'd7ecf1', ', vertical-gradient(#63707d #3f5062 #54626f 0.5 1)'),
    ]
    # Five-pixel dilation on the 4x master, quantized at display density.
    for radius in range(1, 11):
        if radius > 1:
            yield f'@media (min-resolution: {(radius-.5)/1.25:g}x) {{'
        for pseudo, fill, edge, gradient in states:
            target = button + pseudo + ' .content'
            if pseudo == ':hover':
                target += ', ' + button + ':focus .content'
            yield f'{target} {{ color:#{fill};font-effect:outline({radius}px #{edge}f2){gradient}; }}'
        if radius > 1:
            yield '}'


def _page(output, ui, images, page, blanks):
    preview = page == 'picturePreviewWindow'
    path = output / f'layouts/{page}.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    windows = {e.get('Name'): e for e in ET.parse(ui / f'layouts/{page}.xml').iter('Window')}
    for name in ('Root', 'di'):
        node = nodes[name]
        node.set('class', node.get('class') + ' fill-viewport')
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-pictures')
    frame_layer(root, windows['Window14' if preview else 'Window2'], images, document)
    states = {'normal': 'olNormalImage', 'hover': 'olHighlightImage',
              'pressed': 'olPushedImage', 'disabled': 'olDisabledImage'}
    labels = {'BtnLeft': '上一页', 'BtnRight': '下一页'}
    rules = []
    for name, node in nodes.items():
        if name in ('zuoshang', 'shang', 'youshang', 'youzhong', 'youxia', 'xia', 'zuoxia', 'zuozhong'):
            node.set('style', 'display:none;')
            for old in node.findall('img'):
                node.remove(old)
            continue
        # Selection mask moves into the selected thumbnail at run time.
        if name != 'ImgSelectMask':
            node.set('data-layout-owned', 'left top width height')
        if name in ('Root', 'di'):
            continue
        window = windows[name]
        props = {p.get('Name'): p.get('Value') for p in window.findall('Property')}
        live_button = name in labels and blanks is not None
        if live_button:
            node.set('class', node.get('class') + ' gallery-page')
            node.set('data-layout-owned', node.get('data-layout-owned') + ' image text-style')
            node.find("span[@class='content']").text = labels[name]
        for image in node.findall('img'):
            state = image.get('class').split()[-1]
            ref = props.get(states[state]) or props.get('olBackgroundImage')
            if live_button:
                image.set('src', _button_plate(images, blanks, ref.split('galleryHD_')[1]))
            elif ref and not ref.startswith('set:OiramLook '):
                image.set('src', images.sprite(ref))
        if name == 'ImgSelectMask':
            continue
        style = placement(window)
        if re.fullmatch(r'Img\d+', name):
            node.set('class', node.get('class') + f' picture-column-{(int(name[3:])-1)%5}')
            node.set('data-layout-owned', node.get('data-layout-owned') + ' image')
        elif name == 'Image':
            rules.extend(_artwork(images, ui, node))
        elif name == 'BtnClose':
            style += 'left:100%;margin-left:-46dp;'
        elif name == 'anniukuang':
            style += 'left:100%;margin-left:-320dp;'
        rules.append(f'.adaptive-pictures [data-name="{name}"] {{ {style} }}')
    if preview:
        rules.extend(_grid())
    else:
        # min(W - 320, W/2 + 132) changes branch at W = 904.
        rules.append('@media (min-aspect-ratio: 113/75) { .adaptive-pictures [data-name="anniukuang"]'
                     ' { left:50%;margin-left:132dp; } }')
        if blanks is not None:
            rules.extend(_labels())
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')


def build_pictures(output, ui, picture_blanks=None):
    images = PageImages(ui, output)
    for page in ('picturePreviewWindow', 'PictureViewWindow'):
        _page(output, ui, images, page, picture_blanks)
    return list(images.members.values())
