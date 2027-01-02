"""Build the native title screen from a local adaptive HD imageset."""
import hashlib
import xml.etree.ElementTree as ET
from PIL import Image, ImageChops, ImageFilter


BUTTONS = {
    'BtnNewGame': 'xindekaishi', 'BtnLoadGame': 'jiudehuiyi', 'BtnExit': 'likaiyouxi',
    'BtnMovie': 'qianchengyimeng', 'BtnInfomation': 'youxixunxi', 'BtnAboutPal': 'xianjiantanmi',
    'BtnQuest': 'xianjianwenda', 'BtnPicture': 'danqinhuijuan',
}


def title_effects():
    """RmlUi instantiates effect lengths as integer pixels, even for dp units."""
    selector = '#main-menu.adaptive-title .hd-button'
    # 95 px glyphs and a 6.5 px pale outer rim on the 4x master.
    # Approximate half-pixel coverage with a soft outer layer. Use x (context
    # density), so portrait and ultrawide follow the same scale as UiViewport.
    states = [
        ('', 'fff7ad', 'f0', ''),
        (':hover', 'fff18d', 'f2', ', vertical-gradient(#fb800d #9c2b10 #ea4807 0.5 1)'),
        (':active', 'ffeb7e', 'f5', ', vertical-gradient(#fb7c0d #99260f #e83f05 0.5 1)'),
        (':disabled', 'fff7ad', '99', ''),
    ]
    for half_steps in range(2, 25):
        radius = half_steps // 2
        soft = radius + half_steps % 2
        blur = max(1, round(half_steps / 5))
        opacity = '78' if soft > radius else '30'
        if half_steps > 2:
            threshold = (half_steps - 0.5) / 3.25
            yield f'@media (min-resolution: {threshold:.7f}x) {{'
        for state, color, alpha, gradient in states:
            target = selector + state + ' > .content'
            if state == ':hover':
                target += ', ' + selector + ':focus > .content'
            yield (f'{target} {{ font-effect:glow({soft}px {blur}px 0px 0px #{color}{opacity}), '
                   f'outline({radius}px #{color}{alpha}){gradient}; }}')
        if half_steps > 2:
            yield '}'


def blank_button(blanks, key):
    paths = list(blanks.glob('*_' + key + '.png'))
    if len(paths) != 1:
        raise ValueError('Expected one blank button for ' + key)
    with Image.open(paths[0]) as image:
        if image.size != (528, 220) or 'A' not in image.getbands():
            raise ValueError('Expected 528x220 transparent button: ' + key)
        return image.convert('RGBA')


def repair_about_plate(plate, intact, corner):
    # The old cutout follows a different branch position. Restore the plate
    # only where the actual top-right ornament leaves the background exposed.
    # Both blank buttons come from the same master, with opposite cutouts.
    scale = 4
    region = (296, 132, 528, 220)
    x0, y0, x1, y1 = region
    sx = corner.width / (308.888889 * scale)
    sy = corner.height / (371.111111 * scale)
    left = corner.width - 132 * scale * sx
    top = 115 * scale * sy
    coverage = corner.getchannel('A').resize((x1-x0, y1-y0), Image.Resampling.BILINEAR,
        box=(left+x0*sx, top+y0*sy, corner.width, top+y1*sy))
    # Allow one logical pixel of overlap for subpixel placement/filtering.
    exposed = ImageChops.invert(coverage.filter(ImageFilter.MinFilter(9)))
    original = plate.crop(region)
    donor = intact.crop(region)
    missing = ImageChops.subtract(donor.getchannel('A'), original.getchannel('A'))
    mask = ImageChops.multiply(exposed, missing.point(lambda a: min(255, a*8)))
    plate.paste(donor, (x0, y0), mask)


def build_title(output, assets, imagesets, blanks):
    document = ET.parse(output / 'layouts/MainWindow.rml')
    canvas = document.find(".//div[@id='canvas']")
    controls = {node.get('data-name'): node for node in canvas.iter() if node.get('data-name')}
    canvas.set('class', 'viewport-canvas')
    for name in ('Root', 'di', 'an'):
        node = controls[name]
        node.set('class', node.get('class') + ' fill-viewport')
    controls['Root'].set('id', 'main-menu')
    controls['Root'].set('class', controls['Root'].get('class') + ' adaptive-title')
    head = document.find('head')
    ET.SubElement(head, 'link', type='text/rcss', href='../main_menu.rcss')
    with (output / 'main_menu.rcss').open('a', encoding='utf-8', newline='\n') as stylesheet:
        stylesheet.write('\n' + '\n'.join(title_effects()) + '\n')
    frame = controls['di']
    # Keep the two completion ornaments and the original button event targets.
    for child in list(frame):
        if child.get('data-name') not in ('youxia', 'youxia1'):
            if child.get('data-name'):
                # Retain the original control identities for Session and verify_ui.
                child[:] = []
                child.set('style', 'display:none;')
            else:
                frame.remove(child)

    members = {}
    (output / 'skins').mkdir(exist_ok=True)
    def load_sheet(name):
        definitions = {item.attrib['Name']: item for item in ET.parse(imagesets / (name+'_0.imageset')).iter('Image')}
        with Image.open(imagesets / (name+'0.png')) as source:
            return definitions, source.convert('RGBA')

    definitions, atlas = load_sheet('Abiaoti4')

    def sprite(key):
        if key not in members:
            if key not in definitions:
                raise ValueError('Missing adaptive title sprite: ' + key)
            attrs = definitions[key].attrib
            x, y, w, h = (int(attrs[field]) for field in ('XPos', 'YPos', 'Width', 'Height'))
            if min(x, y) < 0 or min(w, h) <= 0 or x+w > atlas.width or y+h > atlas.height:
                raise ValueError('Invalid adaptive title crop: ' + key)
            member = 'skins/title-' + key + '.tga'
            path = output / member
            atlas.crop((x, y, x+w, y+h)).save(path)
            members[key] = dict(file=member, source=key, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        return '../' + members[key]['file']

    # The frame sits below the completion ornaments. Inline offsets use the
    # same dp scale as the source buttons, including during window resizing.
    layer = ET.Element('div', {'class': 'widget fill-viewport'})
    frame.insert(0, layer)

    def piece(key, position, width, height):
        ET.SubElement(layer, 'img', src=sprite(key), style=(
            f'position:absolute; pointer-events:none; {position} width:{width}dp; height:{height}dp;'))

    for side, anchor in [('L', 'left:-1.5dp'), ('R', 'right:0dp')]:
        for tile in range(-3, 4):
            piece('Sample01'+side, f'{anchor}; top:50%; margin-top:{600*tile-300}dp;', 25, 600)
    for edge, anchor in [('T', 'top:0'), ('B', 'bottom:0')]:
        for index, part in enumerate(('L1', 'L0', 'C', 'R0', 'R1')):
            piece('Adaptive'+edge+part, f'{anchor}; left:50%; margin-left:{480*index-1200}dp;', 480, 8.888889)
        for tile in range(8):
            for part, offset in [('XL', -1671-471*tile), ('XR', 1200+471*tile)]:
                piece('Adaptive'+edge+part, f'{anchor}; left:50%; margin-left:{offset}dp;', 471, 8.888889)
    piece('Sample01TL', 'left:-1.5dp; top:0;', 71.944444, 106.111111)
    piece('Sample01TR', 'right:0; top:0;', 308.888889, 371.111111)
    piece('Sample01BL', 'left:-1.5dp; bottom:0;', 331.944444, 291.944444)
    piece('Sample01BR', 'right:0; bottom:0;', 95.833333, 83.055556)
    with Image.open(output / 'skins/title-Sample01TR.tga') as source:
        corner = source.convert('RGBA')
    logo = controls['logo']
    logo[:] = []
    logo.set('data-layout-owned', 'image')
    ET.SubElement(logo, 'img', {'class': 'sprite normal', 'src': sprite('Sample01logo')})
    for control, sheet, key in [('youxia', 'biaoti', '1youxia'), ('youxia1', 'biaoti2', '1youxia2')]:
        definitions, atlas = load_sheet(sheet)
        ornament = controls[control]
        ornament[:] = []
        ornament.set('data-layout-owned', 'image')
        ET.SubElement(ornament, 'img', {'class': 'sprite normal', 'src': sprite(key)})

    # Reuse the authored, localizable labels including the dual settings entry.
    template = ET.parse(assets / 'layouts/MainWindow.rml')
    for name, base in BUTTONS.items():
        button = controls[name]
        button.set('class', 'widget button has-hover has-pressed has-disabled modern-button hd-button')
        button.set('data-layout-owned', 'image text-style')
        button[:] = []
        for index, state in enumerate(('normal', 'hover', 'pressed'), 1):
            key = base + str(index)
            member = 'buttons/' + key + '.tga'
            path = output / member
            path.parent.mkdir(exist_ok=True)
            plate = blank_button(blanks, key)
            if name == 'BtnAboutPal':
                repair_about_plate(plate, blank_button(blanks, f'xindekaishi{index}'), corner)
            plate.save(path)
            members[key] = dict(file=member, source=key, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
            ET.SubElement(button, 'img', {'class': 'sprite ' + state, 'src': '../' + member})
        ET.SubElement(button, 'img', {'class': 'sprite disabled', 'src': '../buttons/' + base + '1.tga'})
        labels = template.findall(f".//button[@data-source-control='{name}']/span")
        if not labels:
            raise ValueError('Missing title label: ' + name)
        button.extend(labels)
    document.write(output / 'layouts/MainWindow.rml', encoding='utf-8')
    return list(members.values())
