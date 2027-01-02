"""Native dual-panel spell and stunt browser for the multi-aspect UI."""
import hashlib
import json
import re
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_menu import piece, skin
from adaptive_pages import PageImages, placement


_ELEMENTS = {'PicWater': '5water', 'PicEarth': '5earth', 'PicFire': '5fire',
             'PicWind': '5wind', 'PicThurder': '5thurder'}


class MagicImages(PageImages):
    """Use full-resolution masters without enlarging the shared gy0 sheet."""

    def __init__(self, ui, output):
        super().__init__(ui, output)
        self.masters = ui / 'wuling'
        self.overrides = {}
        if not self.masters.exists():
            return  # Older external art sets only have the packed sprites.
        manifest = json.loads((self.masters / 'manifest.json').read_text(encoding='utf-8'))
        sprites = {'wuling': 'gy0'}
        sprites.update({base + suffix: 'maimai0' for base in _ELEMENTS.values()
                        for suffix in ('_s', '_l')})
        for key, sheet in sprites.items():
            entry = manifest[key]
            path = self.masters / (key + '.png')
            if entry['atlas'] != sheet or hashlib.sha256(path.read_bytes()).hexdigest() != entry['sha256']:
                raise ValueError(f'Invalid five-element master: {key}')
            self.overrides[f'set:{sheet} image:{key}'] = sheet, key, path, entry

    def crop(self, reference):
        if reference not in self.overrides:
            return super().crop(reference)
        sheet, key, path, entry = self.overrides[reference]
        with Image.open(path) as source:
            image = source.convert('RGBA')
        if list(image.size) != entry['size'] or list(image.getchannel('A').getextrema()) != entry['alpha']:
            raise ValueError(f'Invalid five-element dimensions or alpha: {key}')
        return sheet, key, image


def _source_uris(source):
    # Match the URI emitted by OriginalImageUri. Escaped commas keep atlas
    # coordinates inside a single selector in RmlUi's RCSS parser.
    result = {}
    for name in ('gy', 'maimai', 'duihuakuang'):
        atlas = ET.parse(source / f'imagesets/{name}_0.imageset').getroot()
        member = atlas.get('Imagefile').replace('\\', '/').removeprefix('gamedata/ui/')
        for image in atlas.findall('Image'):
            box = ','.join(image.get(k) for k in ('XPos', 'YPos', 'Width', 'Height'))
            uri = f'pal4-ui:{member}?{box},0'
            result[image.get('Name')] = uri.replace(',', r'\,')
    return result


def _dynamic_images(nodes, images, source, rules):
    # Keep the controller's real source sprite. Its URI changes with the
    # element, skill kind and learning state, including after a role switch.
    uris = _source_uris(source)
    elements = _ELEMENTS
    icons = ('skillattack', 'skillbuff', 'skillcure')
    rules.append('.adaptive-magic .magic-replacement { display:none; }')
    for key in [*icons, *(base + suffix for base in elements.values() for suffix in ('_l', '_s'))]:
        selector = f'.adaptive-magic .normal[src="{uris[key]}"]'
        rules.append(f'{selector} {{ opacity:0; }}')
        rules.append(f'{selector} ~ .magic-{key} {{ display:block; }}')
    for name, node in nodes.items():
        if name in elements:
            sheet = 'maimai0'
            keys = (elements[name] + '_s', elements[name] + '_l')
        elif re.fullmatch(r'(Magicpic|Stuntpic)\d+', name):
            sheet = 'gy0'
            keys = icons
        else:
            continue
        for key in keys:
            ET.SubElement(node, 'img', {'class': f'sprite magic-replacement magic-{key}',
                          'src': images.sprite(f'set:{sheet} image:{key}')})

    # RefreshColours writes inline display settings on the original button
    # layers. Hide only the matched skin's pixels, leaving the input and
    # dynamic text in place. In particular, do not lock the size of a copy
    # of BtnMagicPoint0 made by the optional refund service.
    for base in ('bottonskill', 'bottonskilllearn'):
        selector = f'.adaptive-magic .normal[src="{uris[base]}"]'
        rules.append(f'{selector} ~ .magic-{base} {{ display:block; }}')
        for suffix in ('', '1', '2', '3'):
            rules.append(f'.adaptive-magic .sprite[src="{uris[base+suffix]}"] {{ opacity:0; }}')
        for index in range(6):
            node = nodes[f'BtnMagicPoint{index}']
            layer = ET.Element('div', {'class': f'widget fill-viewport magic-replacement magic-{base}'})
            node.insert(list(node).index(node.find("span[@class='content']")), layer)
            for state, suffix in [('idle', ''), ('over', '1'), ('down', '2'), ('off', '3')]:
                ET.SubElement(layer, 'img', {'class': 'sprite action-' + state,
                              'src': images.sprite(f'set:duihuakuang0 image:{base}{suffix}')})
    rules.append("""
.adaptive-magic .action-over, .adaptive-magic .action-down, .adaptive-magic .action-off { display:none; }
.adaptive-magic button:hover .action-idle, .adaptive-magic button:focus .action-idle { display:none; }
.adaptive-magic button:hover .action-over, .adaptive-magic button:focus .action-over { display:block; }
.adaptive-magic button:active .action-idle, .adaptive-magic button:active .action-over { display:none; }
.adaptive-magic button:active .action-down { display:block; }
.adaptive-magic button:disabled .action-idle, .adaptive-magic button:disabled .action-over,
.adaptive-magic button:disabled .action-down { display:none; }
.adaptive-magic button:disabled .action-off { display:block; }
""")


def build_magic(output, ui, blanks=None, source=None):
    from adaptive_equipment import bind_character_caption
    from adaptive_property import bind_category, bind_sidebar

    path = output / 'layouts/magicWindow.rml'
    doc = ET.parse(path)
    ET.SubElement(doc.find('head'), 'link', type='text/rcss', href='../sequence_layers.rcss')
    canvas = doc.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/magicWindow.xml')
    windows = {w.get('Name'): w for w in layout.iter('Window')}
    images = MagicImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-magic')
    root.set('data-layout-owned', 'left top width height')
    flourish = windows['AitherLeftFlourish']
    root.insert(0, piece(ET.Element('div'), flourish, images, placement(flourish)))

    # The five-element diagram and skill details retain their relative
    # positions on a centered sheet. The category strip stays on the right
    # edge and the entire browser remains top-aligned on portrait displays.
    panels = {'ImageWuling': 27, 'MagicInfoPanel': 338, 'EditMagicInfo': 370, 'EditMagicProp': 370}
    rules = [
        '#canvas .adaptive-magic { left:0;top:0;width:100%;height:523dp; }',
        # In the running HD menu this panel is opaque despite its XML alpha.
        '.adaptive-magic [data-name="ImageWuling"] { opacity:1; }',
        '.adaptive-magic .magic-action:disabled .content { opacity:0.5; }',
        # SetSelected uses .chosen independently of keyboard focus. The
        # pressed sprite supersedes the selected art until pointer release.
        '.adaptive-magic .hd-category:active .selected { display:none; }',
    ]
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = windows[name]
        style = placement(window)
        if name in panels:
            style += f'left:50%;margin-left:{panels[name]-400}dp;'
        if name.startswith('BtnMagicPoint'):
            node.set('class', node.get('class') + ' magic-action')
        rules.append(f'.adaptive-magic [data-name="{name}"] {{ {style} }}')
        if name == 'zuozi':
            bind_sidebar(node, images, blanks, doc)
        elif name == 'StaticRoleName':
            bind_character_caption(node, rules)
        else:
            skin(node, window, images)
            if window.find("Property[@Name='HoverSegImage']") is not None:
                node.set('data-layout-owned', 'image')
                bind_category(node, window, images, ui)
    if source:
        _dynamic_images(nodes, images, source, rules)
    ET.SubElement(doc.find('head'), 'style').text = '\n'.join(rules)
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
