"""Native SystemSetting groups and controls from the multi-aspect HD release."""
import hashlib
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageStat

from adaptive_menu import source_image, skin
from adaptive_pages import PageImages, placement
from adaptive_property import bind_sidebar, restore_ink_area, save_unprinted
from adaptive_storage import bind_storage
from project_paths import RMLUI_ASSETS


def _save(images, name, reference, image):
    member = 'skins/' + name + '.tga'
    path = images.output / member
    image.save(path)
    images.members[member] = dict(file=member, source=reference,
                                  sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return '../' + member


def _pressed_enamel(source, radial):
    # The cyan outline crosses the interline gap in the pressed artwork.
    # Only sample blue enamel, excluding ink, cyan strokes and the metal rim.
    rgb = source.convert('RGB')
    _, green, blue = rgb.split()
    samples = ImageChops.darker(
        ImageChops.subtract(blue, green).point(lambda d: 255 if d >= 14 else 0),
        blue.point(lambda b: 255 if 55 <= b <= 150 else 0))
    samples = ImageChops.darker(samples, radial.point(lambda r: 255 if r <= 143 else 0))
    if not samples.getbbox():
        raise ValueError('Missing blue enamel in pressed SystemSetting disc')
    mean = tuple(round(v) for v in ImageStat.Stat(rgb, mask=samples).mean)
    enamel = Image.new('RGB', source.size, mean)
    # Fill broad gaps first, then restore the local shading from the same
    # button. A radial fill would mirror the lower reflection above the text.
    for radius in (source.width * .06, source.width * .024):
        for _ in range(4):
            enamel.paste(rgb, mask=samples)
            enamel = enamel.filter(ImageFilter.BoxBlur(radius))
    return enamel


def _raised_enamel(source, radial):
    n = source.width
    # The row between the two lines contains the continuous enamel ramp.
    # Reconstruct the part under the ink using this state's own colours.
    y = round(n * .47)
    stripe = source.crop((0, y-1, n, y+2)).filter(ImageFilter.GaussianBlur(3))
    channels = []
    for channel in stripe.split()[:3]:
        row = [channel.getpixel((x, 1)) for x in range(n)]
        ramp = [(a+b)//2 for a, b in zip(row[n//2:], reversed(row[:n//2]))]
        channels.append(radial.point([ramp[min(len(ramp)-1, round(i*n/360))] for i in range(256)]))
    enamel = Image.merge('RGB', channels)
    # The two reflections are different colours. Sample the clear caps
    # above and below the printed glyphs, then taper towards the centre.
    # Keep the selected, hover and disabled palettes independent.
    for y, rx, ry in ((.17, .27, .115), (.82, .24, .085)):
        sample = source.crop(tuple(round(n*v) for v in (.46, y-.008, .54, y+.008)))
        tint = tuple(round(v) for v in ImageStat.Stat(sample).mean[:3])
        mask = Image.new('L', source.size)
        ImageDraw.Draw(mask).ellipse(((.5-rx)*n, (y-ry)*n, (.5+rx)*n, (y+ry)*n), fill=255)
        enamel.paste(tint, mask=mask.filter(ImageFilter.GaussianBlur(.06*n)))
    return enamel


def _disc(images, reference, state):
    """Separate the HD metal rim from a clean, live-text button face."""
    key = reference.split(' image:')[1]
    face = 'system-circle-face-' + key
    rim = 'system-circle-rim-' + key
    if 'skins/' + face + '.tga' in images.members:
        return ('../skins/' + face + '.tga', '../skins/' + rim + '.tga')
    _, _, source = images.crop(reference)
    if source.width != source.height or source.width not in (187, 216):
        raise ValueError('Unexpected SystemSetting disc: ' + reference)
    radial = Image.radial_gradient('L').resize(source.size)
    enamel = _pressed_enamel(source, radial) if state == 'pressed' else _raised_enamel(source, radial)
    enamel.putalpha(radial.point(lambda r: 255 if r < 160 else 0))
    edge = source.copy()
    edge.putalpha(ImageChops.multiply(source.getchannel('A'), radial.point(lambda r: max(0, (r-151)*38))))
    return _save(images, face, reference, enamel), _save(images, rim, reference, edge)


def _rail(images, window):
    ref = source_image(window)
    _, _, rail = images.crop(ref)
    if rail.size != (320, 1496):
        raise ValueError('Unexpected SystemSetting rail size')
    # This master also includes the four captions underneath the buttons.
    # Clear only the inner enamel. Keep its bevels and connecting scrolls.
    draw = ImageDraw.Draw(rail)
    for cx, cy, radius in [(49, 50, 22), (35, 141, 22), (50, 223, 22), (42, 304, 25)]:
        draw.ellipse(((cx-radius)*4, (cy-radius)*4, (cx+radius)*4, (cy+radius)*4), fill='#56d6e8')
    return _save(images, 'system-sidebar-background', ref, rail)


def _option_plates(images):
    # Use the single-character master for every label of a given state. The
    # horizontal gradient is constant across the centre of these controls.
    plates = {}
    for state, key in [('normal', 'kai'), ('hover', 'kai2'), ('pressed', 'kai3')]:
        ref = 'set:duihuakuang0 image:' + key
        _, _, plate = images.crop(ref)
        if plate.size != (316, 128):
            raise ValueError('Unexpected SystemSetting option size')
        mask = Image.new('L', plate.size)
        ImageDraw.Draw(mask).rectangle((97, 34, 221, 96), fill=255)
        restore_ink_area(plate, (0, 0, *plate.size), mask)
        plates[state] = save_unprinted(images, ref, plate)
    # The pressed and checked faces differ only in their check mark.
    # Preserve the original mark above the live caption.
    reference = 'set:duihuakuang0 image:kai4'
    selected = images.crop(reference)[2]
    pressed = images.crop('set:duihuakuang0 image:kai3')[2]
    mask = ImageChops.difference(selected, pressed).convert('RGB')
    r, g, b = mask.split()
    alpha = ImageChops.lighter(r, ImageChops.lighter(g, b)).point(lambda v: (v-5)*5)
    mark = Image.new('L', selected.size)
    mark.paste(alpha.crop((180, 42, 292, 109)), (180, 42))
    selected.putalpha(mark)
    plates['mark'] = _save(images, 'hd-system-check', reference, selected)
    return plates


def _option_background(images, window):
    ref = source_image(window)
    _, _, panel = images.crop(ref)
    if panel.size != (1280, 190):
        raise ValueError('Unexpected SystemSetting options panel size')
    for x in (29, 734):
        for y in (10, 93):
            box = (x, y, x+195, y+62)
            ink = panel.crop(box).getchannel('G').point(lambda v: 255 if v < 137 else 0)
            mask = ink.filter(ImageFilter.MaxFilter(13))
            restore_ink_area(panel, box, mask)
    return save_unprinted(images, ref, panel)


def _audio_ornament(node, images, blanks):
    folder = blanks.resolve().parent.parent / '07 商店与帮助' / '商店面板与按钮'
    master = next(folder.glob('* yinyue.png'), None)
    if master:
        with Image.open(master) as ornament:
            uri = _save(images, 'hd-system-audio', master.name, ornament.convert('RGBA'))
        # Keep the sprite-to-text mapping on the original control. Its sibling
        # carries the unprinted medallion behind it.
        return ET.Element('img', src=uri, style='position:absolute;pointer-events:none;' + node.get('style'))
    return None


# The middle stop joins the two rows. Start with the shared HD ramp from
# 09-system/save-load/weight/assets.json and compensate for coverage lost to
# real-time antialiasing. The pressed master runs from pale cyan to teal.
_DISC_STATES = (
    ('normal', ('.hd-system-disc',), '90e2ff 5ccaff 36b2e9'),
    ('selected', ('.hd-system-disc.chosen',), 'f2f679 dcdd50 cac72c'),
    ('selected', ('.system-save-button.chosen',), 'e7d0ff e1aaff d989ff'),
    ('selected', ('[data-name="BtnLoadData"].chosen',), 'a0fed7 53e7b1 06d287'),
    ('hover', ('.hd-system-disc:hover', '.hd-system-disc:focus'), 'ffff86 f7f853 e4e12b'),
    ('pressed', ('.hd-system-disc:active',), '7dfaf8 4edbe4 2cbdce'),
    ('disabled', ('.hd-system-disc:disabled',), '9dbaf0 84a7e0 6b9ccf'),
)


def _disc_rules():
    # Draw only the two-line text on a finer grid. The inverse uniform
    # scale preserves 17/19dp type, original anchors and button hit boxes.
    # Lower the multiplier as the viewport grows to limit glyph atlas cost.
    for threshold, factor in ((0, 3), (1.35, 2.5), (2, 2), (2.75, 1.5)):
        if threshold:
            yield f'@media (min-resolution: {threshold:g}x) {{'
        yield ('.adaptive-system .hd-system-disc .content { '
               f'width:{100*factor:g}%; height:{38*factor:g}dp; transform:scale({1/factor:.8g}); '
               f'font-size:{17*factor:g}dp; line-height:{16*factor:g}dp; }}')
        yield ('.adaptive-system .system-exit-button .content { '
               f'height:{42*factor:g}dp; font-size:{19*factor:g}dp; line-height:{18*factor:g}dp; }}')
        if threshold:
            yield '}'

    # Use identical selector priority for the face and both lines of type.
    # A selected button can therefore still show hover, then pressed, and
    # return to its own colour on release outside the hit rectangle.
    for state, selectors, ramp in _DISC_STATES:
        def targets(child):
            return ', '.join(f'.adaptive-system {s} {child}' for s in selectors)

        # Inline RCSS is XML-serialized. Descendants avoid an escaped child
        # combinator in RmlUi's raw style text.
        yield targets('.sprite') + ' { display:none; }'
        yield targets('.' + state) + ' { display:block; }'
        top, mid, bottom = ramp.split()
        ink = '#45597e' if state == 'disabled' else '#030307'
        # Let the glyph mask alone control coverage against the depressed face.
        alpha = {'pressed': 'ff', 'disabled': 'cc'}.get(state, 'f0')
        # Use the same edge widths on both lines and all colour states.
        for row, a, b in [('first', top, mid), ('last', mid, bottom)]:
            target = targets(f'.system-button-line:{row}-child')
            yield (f'{target} {{ color:{ink}; font-effect:'
                   f'relative-outline(1.23 17 #{a}{alpha} #{b}{alpha}), '
                   f'relative-outline(0.15 17 {ink}); }}')


def _button(node, window, template, images, plates):
    """Keep authored RML labels and source hit boxes, replacing only the art."""
    node.set('data-layout-owned', 'image text-style')
    node.set('class', template.get('class'))
    node[:] = list(template)
    if 'system-circle-button' in template.get('class').split():
        node.set('class', node.get('class') + ' hd-system-disc')
        states = {'normal': 'olNormalImage', 'hover': 'olHighlightImage', 'pressed': 'olPushedImage',
                  'disabled': 'olDisabledImage', 'selected': 'olSelectedImage'}
        for layer in node.findall('div'):
            state = layer.get('class').split()[-1]
            prop = states[state]
            ref = window.find(f"Property[@Name='{prop}']").get('Value')
            for role, uri in zip(layer.findall('img'), _disc(images, ref, state)):
                role.set('src', uri)
    else:
        for layer in node.findall('img'):
            state = layer.get('class').split()[-1]
            layer.set('src', plates['mark'] if state == 'selection-mark' else plates.get(state, plates['pressed']))


_STYLE = '''
#canvas .adaptive-system {
    left:0; top:0; width:100%; height:auto; bottom:75dp; overflow:visible;
}
.adaptive-system .hd-system-disc .content {
    transform-origin:0% 0%; font-family:pal4-libian; font-weight:normal;
    top:10dp; letter-spacing:0; font-effect:none;
}
.adaptive-system .system-exit-button .content { top:13.5dp; }
.adaptive-system .system-panel-caption {
    font-size:21dp; text-align:center; color:#0d0511;
    font-effect:glow(1px 3px 0px 0px #f7dfff), relative-outline(1.5 31 #f5eafa);
}
.adaptive-system .widget .sprite.caption-audio {
    top:0; line-height:38dp; font-size:20dp; color:#080511;
    font-effect:relative-outline(1.5 30 #fbfaff);
}
.adaptive-system .option-text-button .content {
    color:#040409; font-size:16dp; line-height:32dp; top:1dp;
    font-effect:relative-outline(1.5 24 #e6fcff);
}
.adaptive-system .option-text-button:hover .content,
.adaptive-system .option-text-button:focus .content {
    color:#5a2d0b; font-effect:relative-outline(1.5 24 #fffece);
}
.adaptive-system .option-text-button.chosen .content,
.adaptive-system .option-text-button:active .content {
    color:#040409; font-effect:relative-outline(1.5 24 #e6fcff);
}
.adaptive-system .system-stat .content { white-space:pre; line-height:23dp; text-align:left; }
'''


def build_system(output, ui, blanks, *, lisu=False):
    path = output / 'layouts/SystemSetting.rml'
    document = ET.parse(path)
    head = document.find('head')
    for sheet in ('text_buttons.rcss', 'system_buttons.rcss'):
        ET.SubElement(head, 'link', type='text/rcss', href='../' + sheet)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-system')
    root.set('data-layout-owned', 'left top width height')
    windows = {e.get('Name'): e for e in ET.parse(ui / 'layouts/SystemSetting.xml').iter('Window')}
    template = ET.parse(RMLUI_ASSETS / 'layouts/SystemSetting.rml')
    authored = {e.get('data-source-control'): e for e in template.iter() if e.get('data-source-control')}
    images = PageImages(ui, output)
    rules = [_STYLE, *_disc_rules()]
    if lisu:
        rules.append('.adaptive-system .option-text-button .content { font-family:pal4-lisu; font-weight:normal; }')
    # RmlUi glow uses integer pixels. Keep the 1px/3px glow at 1600x900
    # and increase its radius with the display scale, like the side title.
    for radius in range(2, 7):
        rules.append(f'@media (min-resolution: {(radius-.5)/.75:g}x) {{ '
                     f'.adaptive-system .system-panel-caption {{ font-effect:glow({radius}px {radius*3}px '
                     '0px 0px #f7dfff), relative-outline(1.5 31 #f5eafa); } }')
    flourish = windows['AitherLeftFlourish']
    root.insert(0, ET.Element('img', src=images.sprite(source_image(flourish)),
                              style='position:absolute;pointer-events:none;' + placement(flourish)))
    # adaptive_pages::Apply centres complete groups. TallGameplay keeps the
    # right rail at its 4:3 distance from the bottom, independent of aspect.
    panels = {'SettingWindow0': 41, 'SettingWindow1': 40, 'SettingWindow2': 40, 'Savewindowblanknew': 9}
    rail = {'kuang': 563, 'BtnSaveData': 265, 'BtnLoadData': 356, 'BtnSystemSetting': 438, 'BtnExit': 523}
    plates = _option_plates(images)
    storage = set(nodes['SaveWindow0'].iter())
    for name, node in nodes.items():
        if node is root or node in storage:
            continue
        window = windows[name]
        rect = placement(window)
        if name in panels:
            rect += f'left:50%;margin-left:{panels[name]-400}dp;'
        elif name in rail:
            rect += f'top:auto;margin-top:0;bottom:{525-rail[name]}dp;'
        node.set('style', rect)
        if name == 'cucunyouxi':
            bind_sidebar(node, images, blanks, document)
        elif name == 'kuang':
            node.find('img').set('src', _rail(images, window))
            node.set('data-layout-owned', 'image')
        elif name == 'zi':
            ornament = _audio_ornament(node, images, blanks)
            if ornament is not None:
                audio = nodes['SettingWindow0']
                audio.insert(list(audio).index(node), ornament)
        elif name == 'xia2':
            node.find('img').set('src', _option_background(images, window))
            node.set('data-layout-owned', 'image')
            # Ink centres on the two columns of the HD kuang20 master lie
            # at 63dp and 415dp, with the first row slightly above its button.
            captions = authored[name].findall("span[@class='system-panel-caption']")
            for label, (x, y) in zip(captions, ((16, 7.5), (16, 51), (368.5, 7.5), (368.5, 50)), strict=True):
                label.set('style', f'left:{x}dp;top:{y}dp;width:94dp;')
                node.append(label)
        elif name.startswith('Btn'):
            _button(node, window, authored[name], images, plates)
        elif name.startswith('ScroolAudio'):
            for state in ('Normal', 'Highlight'):
                ref = window.find(f"Property[@Name='olxThumb{state}Image']").get('Value')
                node.set('data-thumb-' + state.lower(), images.sprite(ref))
        elif name.startswith('StaticInfo'):
            node.set('class', node.get('class') + ' system-stat')
        elif node.find('img') is not None:
            skin(node, window, images)
            node.set('data-layout-owned', 'image')
    bind_storage(document, ui, images, rules)
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
