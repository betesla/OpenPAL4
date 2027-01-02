"""Compile local multi-aspect UI assets into native RmlUi documents."""
import hashlib
import re
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops, ImageFilter


_HEADINGS = {
    'Sample02TR': '旧的回忆', 'Sample03TR': '前尘忆梦', 'Sample04TR': '游戏讯息',
    'Sample05TR': '仙剑探密', 'Sample06TR': '仙剑问答', 'Sample08TR': '丹青绘卷',
}


def _clear_heading(image):
    # The six 0.1.3 corners have different foliage. Detect the olive ink
    # only inside the title, at a fixed distance from the right edge.
    scale = image.height / 318
    box = tuple(round(v) for v in (image.width-498*scale, 42*scale,
                                   image.width-40*scale, 155*scale))
    patch = image.crop(box)
    r, g, b, a = patch.split()
    ink = ImageChops.darker(ImageChops.subtract(g, b).point(lambda v: 255 if v > 18 else 0),
                            ImageChops.subtract(r, b).point(lambda v: 255 if v > 3 else 0))
    ink = ImageChops.darker(ink, g.point(lambda v: 255 if v < 135 else 0))
    ink = ImageChops.darker(ink, a.point(lambda v: 255 if v > 180 else 0))
    coverage = ink.histogram()[255] / (patch.width * patch.height)
    if not 0.07 < coverage < 0.2:  # Already blank or a different artwork.
        return
    # Interpolate from neighbouring lit pixels, excluding the baked rim.
    # The premultiplied blur normalizes by the available sample weight.
    mask = ink.filter(ImageFilter.MaxFilter(2 * max(1, round(5*scale)) + 1))
    samples = patch.copy()
    samples.putalpha(ImageChops.subtract(a, mask))
    fill = samples.convert('RGBa').filter(ImageFilter.GaussianBlur(14*scale)).convert('RGBA')
    # Smooth rounding noise where the available sample weight was low.
    fill = fill.filter(ImageFilter.GaussianBlur(2*scale))
    fill.putalpha(a)
    image.paste(fill, box, mask.filter(ImageFilter.GaussianBlur(1.6*scale)))


def _heading_rules():
    yield ('.frame-heading { position:absolute; pointer-events:none; right:0; top:4.5dp; '
           'width:180dp; height:60dp; line-height:60dp; white-space:pre; text-align:center; '
           'font-family:pal4-libian; font-size:36dp; color:#1d3005; }')
    for radius in range(1, 7):
        if radius > 1:
            yield f'@media (min-resolution: {(radius-0.5)*1.5:g}x) {{'
        yield (f'.frame-heading {{ font-effect:glow({radius}px {radius*2}px 0px 0px #fcffbe70), '
               f'outline({radius}px #ffffcbb0); }}')
        if radius > 1:
            yield '}'


def placement(window, *, center_vertical=False):
    """Compile a fixed-size CEGUI rectangle, retaining both parent anchors."""
    rect = window.find("Property[@Name='UnifiedAreaRect']").attrib['Value']
    x, left, y, top, x2, right, y2, bottom = map(float, re.findall(r'-?\d+(?:\.\d+)?', rect))
    if x != x2 or y != y2 or right <= left or bottom <= top:
        raise ValueError(f"Unsupported adaptive rectangle for {window.get('Name')}: {rect}")
    if center_vertical:
        # Keep the authored offsets in a 600 dp design area on tall screens.
        dy = (y - .5) * 600
        y, top, bottom = .5, top + dy, bottom + dy
    return (f'left:{100*x:g}%;margin-left:{left:.9g}dp;top:{100*y:g}%;margin-top:{top:.9g}dp;'
            f'width:{right-left:.9g}dp;height:{bottom-top:.9g}dp;')


class PageImages:
    def __init__(self, ui, output):
        self.output = output
        self.folder = ui / 'imagesets'
        self.members = {}
        self.sheets = {}
        self.paths = {}
        (output / 'skins').mkdir(exist_ok=True)
        for path in self.folder.glob('*.imageset'):
            with path.open('rb') as stream:
                root = next(ET.iterparse(stream, events=('start',)))[1]
                self.paths[root.get('Name')] = path

    def crop(self, reference):
        match = re.fullmatch(r'set:([\w-]+) image:([\w-]+)', reference)
        if not match:
            raise ValueError(f'Invalid sprite reference: {reference}')
        sheet, key = match.groups()
        if sheet not in self.sheets:
            root = ET.parse(self.paths[sheet]).getroot()
            name = re.split(r'[/\\]', root.attrib['Imagefile'])[-1]
            with Image.open(self.folder / name) as source:
                self.sheets[sheet] = root, source.convert('RGBA')
        root, atlas = self.sheets[sheet]
        part = root.find(f"Image[@Name='{key}']")
        if part is None:
            raise ValueError(f'Missing sprite: {reference}')
        x, y, w, h = (int(part.get(k)) for k in ('XPos', 'YPos', 'Width', 'Height'))
        if min(x, y) < 0 or min(w, h) <= 0 or x+w > atlas.width or y+h > atlas.height:
            raise ValueError(f'Invalid crop: {reference}')
        return sheet, key, atlas.crop((x, y, x+w, y+h))

    def sprite(self, reference):
        if reference not in self.members:
            sheet, key, image = self.crop(reference)
            if key in _HEADINGS:
                _clear_heading(image)
            member = f'skins/hd-{sheet}-{key}.tga'
            path = self.output / member
            image.save(path)
            self.members[reference] = dict(file=member, source=reference,
                                           sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        return '../' + self.members[reference]['file']


def frame_layer(root, frame, images, document):
    layer = ET.Element('div', {'class': 'widget fill-viewport'})
    root.insert(0, layer)
    for tile in frame.findall('Window'):
        ref = tile.find("Property[@Name='Image']").attrib['Value']
        ET.SubElement(layer, 'img', src=images.sprite(ref),
                      style='position:absolute;pointer-events:none;' + placement(tile))
        key = ref.split(' image:')[-1]
        if key in _HEADINGS:
            ET.SubElement(layer, 'span', {'class': 'frame-heading'}).text = _HEADINGS[key]
            ET.SubElement(document.find('head'), 'style').text = '\n'.join(_heading_rules())


def bind_scrollbar(node, window, images):
    for prop in window.findall('Property'):
        name = prop.get('Name')
        if name.startswith('olxVertScrollbar') and prop.get('Value').startswith('set:biaoti20 image:loadHD_'):
            key = name.removeprefix('olxVertScrollbar').removeprefix('x')
            node.set('data-bar-' + key.lower(), images.sprite(prop.get('Value')))


def bind_storage_skin(node, window, images):
    """Use the release's four button states, including the 4x OiramLook plate."""
    states = {'normal': 'olNormalImage', 'hover': 'olHighlightImage',
              'pressed': 'olPushedImage', 'disabled': 'olDisabledImage'}
    for img in node.findall('img'):
        state = img.get('class').split()[-1]
        prop = window.find(f"Property[@Name='{states[state]}']")
        img.set('src', images.sprite(prop.get('Value')))
        node.set('data-layout-owned', 'image')


def bind_slot_art(nodes, windows, images, rules, *, saving=False):
    """Share the same HD list art between title, save points and SystemSetting."""
    # The source uses VertTiled. Keep the 639x106 logical tile and clip the
    # final partial repeat inside the 388dp body instead of scaling the border.
    body = nodes['SaveWindowzhong']
    tile = body.find('img')
    src = tile.get('src')
    body.remove(tile)
    body.set('class', body.get('class') + ' slot-frame')
    rules.append('.widget.slot-frame { overflow:hidden; clip:always; }')
    for y in range(0, 388, 106):
        ET.SubElement(body, 'img', src=src,
                      style=f'position:absolute;pointer-events:none;left:0;top:{y}dp;width:100%;height:106dp;')

    # SlotList paints the actual records, timestamps and thumbnails. Supply
    # only the artwork, leaving all logical dimensions and input data intact.
    listing = nodes['List']
    bind_scrollbar(listing, windows['List'], images)
    for sheet, keys in {
        'kuang0': ['kuang21'],
        'kuang20': ['kuang20', 'kuang21'] if saving else ['kuang21'],
        'gy0': ['xuanzhekuang2', 'tou1b', 'tou2b', 'tou3b', 'tou4b', 'tou1b_2', 'tou2b_2', 'tou4b_2']
    }.items():
        for key in keys:
            listing.set(f'data-card-{sheet}-{key}', images.sprite(f'set:{sheet} image:{key}'))
    # SetPageLabel provides the actual button height. The nested mask has a
    # shorter caption box and must not inherit the button's 51dp line height.
    rules.append('[data-name="SaveWindow1"] .widget .content { text-align:center; white-space:pre; }')


def build_load_page(output, ui):
    path = output / 'layouts/loadWindow.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/loadWindow.xml')
    windows = {e.get('Name'): e for e in layout.iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' fill-viewport adaptive-load')
    frame_layer(root, windows['Window10'], images, document)

    # Old frame decorations remain addressable by Session. The bottom right
    # one still owns the close button, so only strip its old background.
    for name in ('zuoshang', 'zuozhong', 'zuoxia', 'xia', 'shang', 'youzhong', 'youshang', 'youxia'):
        node = nodes[name]
        node.set('data-layout-owned', 'image')
        for img in node.findall('img'):
            node.remove(img)
        if name != 'youxia':
            node.set('style', 'display:none;')

    rules = []
    for name, node in nodes.items():
        if name == 'Root' or node.get('style') == 'display:none;':
            continue
        window = windows[name]
        # SetPage reparents the selection ornament and positions it dynamically.
        if name != 'ImgSelectMask':
            rules.append(f'.adaptive-load [data-name="{name}"] {{ {placement(window)} }}')
        if name in ('youxia', 'List'):
            continue
        bind_storage_skin(node, window, images)
    bind_slot_art(nodes, windows, images, rules)
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
