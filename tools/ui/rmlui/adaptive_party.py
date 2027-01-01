"""Native four-slot party page, driven by the multi-aspect RoleStateWindow."""
import hashlib
import xml.etree.ElementTree as ET

from PIL import Image, ImageFilter

from adaptive_pages import PageImages, placement
from adaptive_property import bind_sidebar, restore_ink_area, save_unprinted


# The order comes from RoleStateWindowInitializer::kPortraits, independent of
# the initial portrait assigned to each slot by the source XML.
PORTRAITS = ('tianhe1', 'hanlinsha1', 'liumenli1', 'ziying1')


def save_piece(images, key, source, image):
    member = f'skins/hd-party-{key}.tga'
    path = images.output / member
    image.save(path)
    images.members[member] = dict(file=member, source=source, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return '../' + member


def nameplates(images):
    # The 0.1.3 sheet includes names. Bridge the lettering with the unprinted
    # bands on either side, retaining the border, alpha and vertical gradient.
    result = {}
    for state, key in [('normal', 'renwuanniu1'), ('selected', 'renwuanniu2'), ('hover', 'renwuanniu3')]:
        reference = 'set:kuang0 image:' + key
        _, _, plate = images.crop(reference)
        if plate.size != (479, 65) or not plate.getbbox():
            raise ValueError('Unexpected party nameplate: ' + key)
        left, right = 132, 347
        for y in range(4, 60):
            first, last = plate.getpixel((left - 1, y)), plate.getpixel((right, y))
            for x in range(left, right):
                t = (x - left + 1) / (right - left + 1)
                plate.putpixel((x, y), tuple(round(a + t * (b - a)) for a, b in zip(first, last)))
        result[state] = save_piece(images, 'name-' + state, reference, plate)
    return result


def clear_seal(image, box):
    # The printed strokes are white on solid vermilion. Preserve the original
    # textured red edges by touching only pixels next to the white strokes.
    mask = image.crop(box).getchannel('G').point(lambda v: 255 if v > 36 else 0)
    mask = mask.filter(ImageFilter.MaxFilter(3))
    for x in (0, mask.width - 1):
        mask.paste(0, (x, 0, x+1, mask.height))
    restore_ink_area(image, box, mask)


def prepare_portraits(images):
    for key in PORTRAITS:
        ref = 'set:kuang0 image:' + key
        _, _, image = images.crop(ref)
        if image.size != (288, 567):
            raise ValueError('Unexpected party portrait size: ' + key)
        clear_seal(image, (217, 141, 244, 164))
        for y in (432, 477, 522):
            box = (30, y-15, 62, y+15)
            patch = image.crop(box)
            mask = Image.new('L', patch.size)
            for j in range(2, 28):
                for i in range(2, 30):
                    if (i-15)**2 + (j-15)**2 < 15**2 and max(patch.getpixel((i, j))[:3]) < 160:
                        mask.putpixel((i, j), 255)
            restore_ink_area(image, box, mask.filter(ImageFilter.MaxFilter(3)))
        save_unprinted(images, ref, image)


LEVEL_STYLE = '''
.role-level .level-digit {
    display:none; width:15dp; height:12dp; pointer-events:none;
    font-family:pal4-libian; font-size:14dp; line-height:12dp; text-align:center; color:white;
}
.role-level .level-digit.level-active { display:block; }
.level-unit {
    position:absolute; width:18dp; height:14dp; line-height:14dp; font-size:14dp;
    font-family:pal4-libian; color:white; text-align:center; pointer-events:none; z-index:2;
}
'''


def add_level_digits(node):
    # Preserve the 20 selector slots expected by ApplyRoleLevel.
    for kind, values in [('tens', range(1, 10)), ('ten', [10]), ('ones', range(10))]:
        for value in values:
            digit = ET.SubElement(node, 'span', {'class': 'level-digit', 'data-level-part': kind,
                                                 'data-level-value': str(value)})
            digit.text = '零一二三四五六七八九十'[value]


def build_party(output, ui, blanks=None, *, simhei=False):
    path = output / 'layouts/RoleStateWindow.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/RoleStateWindow.xml')
    windows = {w.get('Name'): w for w in layout.iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-party')
    root.set('data-layout-owned', 'left top width height')

    # The side rail's first 30dp are transparent. Center the cards in W-75,
    # retaining the original 523dp upper sheet plus half the vertical excess.
    rules = ['''
#canvas .adaptive-party { left:0; top:0; right:75dp; width:auto; bottom:50%; margin-bottom:-223dp; height:auto; }
.adaptive-party .party-caption .content {
    font-family:pal4-libian; font-size:18dp; line-height:18dp; white-space:pre;
    text-align:center; color:#000000; font-effect:outline(1px #ffffff);
}
.party-caption .plate-hover, .party-caption .plate-selected { display:none; }
.party-caption.chosen .plate-normal, .party-caption:focus .plate-normal { display:none; }
.party-caption.chosen .plate-selected, .party-caption:focus .plate-hover { display:block; }
.adaptive-party .party-caption.chosen .content { font-effect:outline(1px #fff8b0); }
.party-level .level-digit { margin-left:1.5dp; }
.adaptive-party .level-unit { left:119dp; top:77.5dp; }
.adaptive-party .party-stat {
    position:absolute; left:15dp; width:20dp; height:20dp; line-height:20dp; font-size:13.5dp;
    text-align:center; font-family:STAT_FONT; color:#060b13; pointer-events:none; z-index:2;
    font-effect:relative-outline(2.08 54 #eaffff);
}
'''.replace('STAT_FONT', 'pal4-simhei' if simhei else 'pal4-system'), LEVEL_STYLE]
    # RmlUi font effect radii are integer device pixels.
    for radius in range(2, 9):
        rules.append(f'@media (min-resolution: {(radius-.5)/.75:g}x) {{'
                     f'.adaptive-party .party-caption .content {{ font-effect:outline({radius}px #ffffff); }}'
                     f'.adaptive-party .party-caption.chosen .content {{ font-effect:outline({radius}px #fff8b0); }} }}')
    flourish = windows['AitherLeftFlourish']
    ref = flourish.find("Property[@Name='BackgroundImage']").get('Value')
    root.insert(0, ET.Element('img', src=images.sprite(ref),
                              style='position:absolute;pointer-events:none;' + placement(flourish)))
    plates = nameplates(images)
    prepare_portraits(images)
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = windows[name]
        rules.append(f'.adaptive-party [data-name="{name}"] {{ {placement(window)} }}')
        if name == 'duilie':
            bind_sidebar(node, images, blanks, document)
        elif name.startswith('RolePanel'):
            node.set('data-layout-owned', 'image')
            node.remove(node.find('img'))
            for i, portrait in enumerate(PORTRAITS):
                ref = 'set:kuang0 image:' + portrait
                active = window.find("Property[@Name='Image']").get('Value') == ref
                klass = 'sprite normal caption-variant' + (' variant-active' if active else '')
                node.insert(i, ET.Element('img', {'class': klass, 'data-variant': str(i), 'src': images.sprite(ref)}))
            ET.SubElement(node, 'span', {'class': 'level-unit'}).text = '级'
            for i, label in enumerate('精气神'):
                ET.SubElement(node, 'span', {'class': 'party-stat', 'style': f'top:{230+25*i}dp;'}).text = label
        elif name.startswith('RoleName'):
            node.set('class', node.get('class') + ' party-caption')
            node.set('data-layout-owned', 'image text-style')
            node[:] = []
            for state, src in plates.items():
                ET.SubElement(node, 'img', {'class': 'sprite plate-' + state, 'src': src})
            ET.SubElement(node, 'span', {'class': 'content'})
        elif name.startswith('RoleLevel'):
            node.set('class', node.get('class') + ' role-level party-level')
            node.set('data-layout-owned', 'text-style')
            node[:] = []
            add_level_digits(node)
        elif not name.startswith('baise'):
            # baise is cleared or recolored by the role selection runtime.
            original = window.find("Property[@Name='Image']")
            if original is not None:
                node.set('data-layout-owned', 'image')
                node.find('img').set('src', images.sprite(original.get('Value')))
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
