"""Retain RmlUi's list and caption bindings on original-asset pages."""
import xml.etree.ElementTree as ET


# Only the child layers are reusable here. The full documents also require
# private artwork and replace the geometry of the original controls.
_CONTROLS = {
    'RoleStateWindow.xml': ('duilie',),
    'PropertyWindow.xml': ('PropertyList', 'PropertyText', 'PropertyClassImage'),
    'EquipmentWindow.xml': ('List', 'PropertyClassImage'),
    'magicWindow.xml': ('zuozi',),
    'SmithWindow.xml': ('ListEquipment', 'ListPrescription', 'StaticEquipmentCaption',
                        'StaticPrescriptionCaption', 'zuozi'),
    'MissionWindow.xml': ('ImageLabel', 'zj'),
    'SystemSetting.xml': ('cucunyouxi',),
    'TradeWindow.xml': ('List', 'StaticGoodsType'),
    'CombatEndingWindow.xml': ('ImgScoreLv', 'ImgName0', 'ImgName1', 'ImgName2', 'ImgName3'),
}

_STYLES = {
    'inventory-column-labels': 'inventory_list.rcss',
    'side-caption': 'side_captions.rcss',
    'caption-glyph': 'text_sprites.rcss',
    'poetry-glyph': 'text_sprites.rcss',
    'ending-rank-caption': 'ending_captions.rcss',
}


def caption_effect(rules, selector, gradient, *, reference_size=None, outline=2):
    if reference_size is not None:
        # Keep the accepted 1600x900 edge at the raster size used by RmlUi.
        pixels = int(reference_size * 1.5)
        rules.append(f'{selector} {{ font-effect:relative-outline({outline:g} {pixels} #fffdfb), '
                     f'vertical-gradient({gradient}); }}')
        return
    # zi0/shuliang and huifu have a 4–5 texel white edge at 3.6x.
    for radius in range(1, 11):
        rule = (f'{selector} {{ font-effect:outline({radius}px #fffdfb), '
                f'vertical-gradient({gradient}); }}')
        rules.append(rule if radius == 1 else f'@media (min-resolution: {(radius-.5)/1.25:g}x) {{ {rule} }}')


def inventory_headings(head, layout, *, lisu):
    """Keep the full-width list labels separate from brown titles and role names."""
    if layout not in ('PropertyWindow.xml', 'SmithWindow.xml', 'EquipmentWindow.xml', 'TradeWindow.xml'):
        return
    rules = []
    if layout != 'EquipmentWindow.xml':
        title = '.baked-text.caption-glyph.caption-brown'
        face = ('font-family:pal4-lisu; font-size:20dp; letter-spacing:0.5dp;' if lisu else
                'font-family:pal4-libian; font-size:18dp; letter-spacing:2.5dp;')
        rules.append(f'{title} {{ {face} color:#472511; line-height:20dp; }}')
        caption_effect(rules, title, '#603a23 #3e2115 #43230f 0.58 1', reference_size=20 if lisu else 18)
    column = '.inventory-column-labels .inventory-column-label'
    rules.append(f'{column} {{ font-family:pal4-libian; font-weight:600; color:#2b285a; font-size:17dp; letter-spacing:-0.5dp; }}')
    if layout == 'PropertyWindow.xml':
        rules.append(f'{column} {{ margin-left:-2.75dp; top:2dp; }}')
    caption_effect(rules, column, '#48447c #211f4f #2b285a 0.42 1', reference_size=17)
    ET.SubElement(head, 'style').text = '\n'.join(rules)


def caption_controls(template):
    """Include variants and slot headings even if no sprite ID was recorded."""
    for control in template.iter():
        name = control.get('data-source-control')
        if name and any({'caption-glyph', 'poetry-glyph'}.intersection(span.get('class', '').split())
                        for span in control.findall('span')):
            yield name, control


def add_control_layers(document, authored, layout, *, poetry_font=False):
    """Supply the named layers required by Session::SetVariant and list views."""
    template = ET.parse(authored)
    head = document.find('head')
    styles = set()
    # Reuse every authored sprite-to-caption mapping. Otherwise converting
    # from the original XML silently brings the lettering back as a texture.
    captions = dict(caption_controls(template))
    for name in dict.fromkeys((*_CONTROLS.get(layout, ()), *captions)):
        target = document.find(f".//*[@data-name='{name}']")
        source = template.find(f".//*[@data-source-control='{name}']")
        if target is None or source is None:
            raise ValueError(f'Missing adaptive binding {layout}/{name}')
        if any(node.get('data-variant') is not None or 'list-content' in node.get('class', '')
               for node in target):
            continue
        # Keep the dynamic content sibling of the fixed column captions.
        # Rebuilding the rows must never delete headers or their variants.
        layers = [node for node in source if node.tag in ('div', 'span')]
        if not layers or any(el.get('src') or el.get('data-source-control')
                             for node in layers for el in node.iter()):
            raise ValueError(f'Expected text-only binding {layout}/{name}')
        if any(child.get('data-name') for child in target):
            raise ValueError(f'Cannot replace nested controls in {layout}/{name}')
        target[:] = layers
        if 'ending-actor-caption' in source.get('class', '').split():
            target.set('class', target.get('class') + ' ending-actor-caption')
        classes = {key for node in layers for key in node.get('class', '').split()}
        if 'inventory-column-labels' not in classes:
            # Suppress the baked caption, but retain the existing control's
            # position, size and dynamic visibility.
            owned = target.get('data-layout-owned', '').split()
            target.set('data-layout-owned', ' '.join(dict.fromkeys(owned + ['image', 'text-style'])))
        styles.update(_STYLES[key] for key in classes if key in _STYLES)
    for filename in sorted(styles):
        href = '../' + filename
        if head.find(f"link[@href='{href}']") is None:
            ET.SubElement(head, 'link', type='text/rcss', href=href)
    if any('poetry-glyph' in label.get('class', '').split()
           for control in captions.values() for label in control.findall('span')):
        family = 'pal4-stxingkai' if poetry_font else 'pal4-libian'
        ET.SubElement(head, 'style').text = f'.widget > .sprite.poetry-glyph {{ font-family:{family}; }}'
    elif captions:
        rules = ['.baked-text.caption-lilac { color:#211f4f; }']
        if layout == 'CombatEndingWindow.xml':
            rules.append('.baked-text.ending-list-caption { margin-top:1.5dp; }')
        if layout == 'gameInfo.xml':
            rules.append('.baked-text.caption-small { font-size:14.5dp; line-height:16dp; margin-top:0.6dp; }')
        if layout == 'magicWindow.xml':
            # Use native outlines in the 17dp heading boxes. Tracking keeps
            # the original 17.75dp advance across the seven-character caption.
            rules.append('.baked-text.caption-lilac { font-weight:600; font-size:15.5dp; letter-spacing:2.25dp; '
                         'margin-top:1.25dp; }')
        # RmlUi's custom gradient takes top, bottom and then the middle stop.
        gradient = '#38376b #19183e #211f4f 0.55 1'
        sizes = {'gameInfo.xml': 14.5, 'magicWindow.xml': 15.5, 'MissionWindow.xml': 20,
                 'CombatEndingWindow.xml': 18}
        caption_effect(rules, '.baked-text.caption-lilac', gradient, reference_size=sizes.get(layout),
                       outline=1.25 if layout == 'CombatEndingWindow.xml' else 2)
        ET.SubElement(head, 'style').text = '\n'.join(rules)


def verify_caption_layers(output, assets):
    """Run after all page skinning so an atlas cannot silently replace live text."""
    for path in (assets / 'layouts').glob('*.rml'):
        generated = output / 'layouts' / path.name
        if not generated.exists():
            continue
        controls = dict(caption_controls(ET.parse(path)))
        if not controls:
            continue
        document = ET.parse(generated)
        for name, source in controls.items():
            target = document.find(f".//*[@data-name='{name}']")
            if (target is None or target.find('img') is not None or
                    'image' not in target.get('data-layout-owned', '').split() or
                    [s.text for s in target.findall('span')] != [s.text for s in source.findall('span')]):
                raise ValueError(f'Lost live caption: {path.name}/{name}')
