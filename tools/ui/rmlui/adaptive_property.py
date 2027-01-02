"""PropertyWindow and shared native menu sidebar artwork."""
import hashlib
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw, ImageFilter, ImageFont

from adaptive_menu import source_image, skin
from adaptive_pages import PageImages, placement


def center_sidebar_letters(label, text, font):
    """Center the ink, compensating for unequal left and right side bearings."""
    label.text = None
    for char in text:
        # Measure once at high resolution during conversion. Only the live
        # character and its font-relative offset go into the RML.
        mask, (origin, _) = font.getmask2(char, mode='L')
        left, _, right, _ = mask.getbbox()
        offset = (font.getlength(char) - left - right - 2 * origin) / (2 * font.size)
        ET.SubElement(label, 'span', {'class': 'side-letter',
                                      'style': f'margin-left:{offset:.5f}em;'}).text = char


def bind_sidebar(node, images, blanks, document):
    """Bind a single blank light column and live label to each numeric variant."""
    if blanks is None:
        return
    folder = blanks.resolve().parent.parent / '09 文字与标题' / '竖排光柱'
    if not folder.is_dir():
        return
    node.set('class', node.get('class') + ' sidebar-title')
    files = {path.stem.split('_')[1]: path for path in folder.glob('*_*_*.png')}
    font = ImageFont.truetype(str(images.output / 'fonts/pal4-libian.ttf'), 400)
    # Some overview labels do not have a separate blank in the archive.
    # Their two/four-character layouts share the same beam height.
    for label in list(node):
        if 'side-caption' not in label.get('class', '').split():
            continue
        text = ''.join(''.join(label.itertext()).split())
        center_sidebar_letters(label, text, font)
        # The release catalogue indexes the original 队列 beam as 队伍.
        source = files.get('队伍' if text == '队列' else text) or files['系统设定' if len(text) == 4 else '物品']
        key = source.stem.rsplit('_', 1)[-1]
        member = f'skins/hd-sidebar-{key}.tga'
        if member not in images.members:
            path = images.output / member
            with Image.open(source) as beam:
                beam.convert('RGBA').save(path)
            images.members[member] = dict(file=member, source=source.name,
                                          sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        classes = label.get('class').split()
        variants = [c for c in classes if c in ('caption-variant', 'variant-active')]
        wrapper = ET.Element('div', {'class': 'hd-sidebar ' + ' '.join(variants),
                                     'data-variant': label.attrib.pop('data-variant')})
        ET.SubElement(wrapper, 'img', src='../' + member,
                      style='position:absolute;left:0;top:0;width:100%;height:100%;pointer-events:none;')
        label.set('class', ' '.join(c for c in classes if c not in variants))
        node.remove(label)
        wrapper.append(label)
        node.append(wrapper)

    # RmlUi glow radii must be integer device pixels. The outline scales
    # continuously from the 2px edge on the 40px reference glyphs.
    rules = []
    for radius in range(2, 9):
        rules.append(f'@media (min-resolution: {radius-.5}x) {{ .side-caption {{ font-effect:'
                     f'glow({radius}px {radius*4}px 0px 0px #fff689ce), relative-outline(2 40 #fff1a0), '
                     'vertical-gradient(#514502 #272201 #050500 0.32 1); } }')
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)


def bind_inventory_list(node, window, images):
    """Let the native scrolling list use the HD sheet at its original metrics."""
    for prop in window.findall('Property'):
        key, ref = prop.get('Name'), prop.get('Value')
        if key.startswith(('olxVertScrollbar', 'olxListHeader', 'olRowSeg', 'olColumnSeg', 'olHoverRow')) and \
                ref.startswith(('set:MultiList0 ', 'set:gy0 ')):
            node.set('data-skin-' + key.lower(), images.sprite(ref))


def restore_ink_area(image, box, mask):
    """Reconstruct only the missing colour inside a print mask, retaining alpha."""
    patch = image.crop(box).convert('RGB')
    # Seed each stroke from its two unprinted margins.
    for y in range(patch.height):
        x = 0
        while x < patch.width:
            if not mask.getpixel((x, y)):
                x += 1
                continue
            start = x - 1
            while x < patch.width and mask.getpixel((x, y)):
                x += 1
            a, b = patch.getpixel((start, y)), patch.getpixel((x, y))
            for k in range(start+1, x):
                patch.putpixel((k, y), tuple(round((u*(x-k) + v*(k-start))/(x-start)) for u, v in zip(a, b)))
    # Diffuse the untouched neighbouring paint into the letter strokes. Start
    # with a wide kernel for broad strokes, then match the edges at texel scale.
    for radius, passes in ((2, 6), (1, 4)):
        for _ in range(passes):
            patch.paste(patch.filter(ImageFilter.BoxBlur(radius)), mask=mask)
    patch.putalpha(image.crop(box).getchannel('A'))
    image.paste(patch, box)


def save_unprinted(images, ref, image):
    """Replace the conversion's in-memory entry, leaving the source atlas intact."""
    sheet, key = ref[4:].split(' image:')
    member = f'skins/hd-{sheet}-{key}-blank.tga'
    path = images.output / member
    image.save(path)
    images.members[ref] = dict(file=member, source=ref, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return '../' + member


def prepare_new_badges(images, rules):
    # This icon's master includes 新. Register the clean frames before skin()
    # looks up the normal, hover, pushed, disabled and selected sprite entries.
    for state, x, y in [('1', 125, 148), ('2a', 121, 144), ('2b', 121, 141),
                        ('3', 128, 152), ('4', 121, 144)]:
        ref = 'set:jingquedianji0 image:xinzeng' + state
        _, _, badge = images.crop(ref)
        if badge.size != (234, 234):
            raise ValueError('Unexpected 新 badge dimensions: ' + ref)
        mask = Image.new('L', (54, 52))
        ImageDraw.Draw(mask).polygon([(5, 13), (13, 5), (43, 5), (49, 18),
                                      (47, 46), (8, 46), (4, 34)], fill=255)
        restore_ink_area(badge, (x-27, y-26, x+27, y+26), mask)
        save_unprinted(images, ref, badge)
    rules.append('''
.hd-category .new-letter {
    position:absolute; left:24.75dp; top:33dp; width:20dp; height:16dp; z-index:5;
    font-family:pal4-libian; font-size:12dp; line-height:16dp; text-align:center;
    pointer-events:none; color:#361900;
}
.hd-category:hover .new-letter, .hd-category:focus .new-letter,
.hd-category.chosen .new-letter, .hd-category:disabled .new-letter {
    left:23.5dp; top:31.5dp; color:#fff000;
}
.hd-category:active .new-letter { left:25.5dp; top:34dp; color:#71a900; }
''')
    for radius in range(1, 7):
        rule = ('.hd-category:hover .new-letter, .hd-category:focus .new-letter, '
                '.hd-category.chosen .new-letter, .hd-category:disabled .new-letter, '
                f'.hd-category:active .new-letter {{ font-effect:outline({radius}px #39070a); }}')
        rules.append(rule if radius == 1 else f'@media (min-resolution: {(radius-.5)/.7:g}x) {{ {rule} }}')


def bind_category(node, window, images, ui):
    """Keep the source hover clock, but substitute both high-resolution frames."""
    sequence = window.find("Property[@Name='HoverSegImage']").get('Value')
    if window.find("Property[@Name='PreciseHitTest'][@Value='False']") is not None:
        node.set('data-layout-owned', (node.get('data-layout-owned', '') + ' hit-test').strip())
    node.set('data-hover-sequence', sequence)
    node.set('class', node.get('class') + ' hd-category')
    if source_image(window) == 'set:jingquedianji0 image:xinzeng1':
        ET.SubElement(node, 'span', {'class': 'new-letter'}).text = '新'
    hover = node.find("img[@class='sprite hover']")
    hover.tag = 'span'
    hover.attrib = {'class': 'sprite hover sequence-layer'}
    frames = ET.parse(ui / 'sequence_images' / (sequence + '.seqimage'))
    for frame in frames.iter('ImageFrame'):
        index = frame.get('Index')
        ref = f"set:{frame.get('Imageset')} image:{frame.get('Image')}"
        cls = 'sequence-frame' + (' sequence-frame-active' if index == '0' else '')
        ET.SubElement(hover, 'img', {'class': cls, 'data-sequence-frame': index, 'src': images.sprite(ref)})


def build_property(output, ui, blanks=None):
    path = output / 'layouts/PropertyWindow.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/PropertyWindow.xml')
    windows = {e.get('Name'): e for e in layout.iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-property')
    root.set('data-layout-owned', 'left top width height')
    head = document.find('head')
    ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    # The list starts at P+338 where P=(W-800)/2. Both detail panes
    # start 31dp further right. High-aspect menus retain their top origin.
    rules = ['''
#canvas .adaptive-property { left:0; top:0; width:100%; height:523dp; }
.adaptive-property .hd-category.chosen .normal, .adaptive-property .hd-category.chosen .hover { display:none; }
.adaptive-property .hd-category.chosen .selected { display:block; }
.adaptive-property .hd-category:active .selected { display:none; }
.adaptive-property .hd-category:active .pressed { display:block; }
''']
    prepare_new_badges(images, rules)
    flourish = windows['AitherLeftFlourish']
    root.insert(0, ET.Element('img', src=images.sprite(source_image(flourish)),
                              style='position:absolute;pointer-events:none;' + placement(flourish)))
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = windows[name]
        rect = placement(window)
        if name == 'PropertyWindow':
            rect += 'left:50%;margin-left:-62dp;'
        elif name in ('PropertyWindow2', 'PropertyWindow3'):
            rect += 'left:50%;margin-left:-31dp;'
        rules.append(f'.adaptive-property [data-name="{name}"] {{ {rect} }}')
        if name == 'PropertyList':
            bind_inventory_list(node, window, images)
        elif name == 'PropertyClassImage':
            bind_sidebar(node, images, blanks, document)
        elif node.find('img') is not None:
            skin(node, window, images)
            node.set('data-layout-owned', 'image')
            if window.find("Property[@Name='HoverSegImage']") is not None:
                bind_category(node, window, images, ui)
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
