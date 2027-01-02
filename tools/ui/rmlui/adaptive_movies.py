"""Native title movie gallery and playback controls from the multi-aspect UI."""
import re
import xml.etree.ElementTree as ET

from adaptive_pages import PageImages, frame_layer, placement


def gallery_rules():
    """Translate adaptive_pages::Apply's clamped linear interpolation to RCSS."""
    # The thumbnail span grows from 617 to 774 while logical width grows
    # from 800 to 3200/3. Only the gaps grow. Preserve the mask's local box.
    span_slope = (774 - 617) / (3200 / 3 - 800)
    caption_slope = (409 - 252 - 133.5) / (3200 / 3 - 800)
    yield '@media (min-aspect-ratio: 4/3) {'
    for column in range(4):
        offset = column / 3 - 0.5
        slope = offset * span_slope
        margin = offset * (617 - 138) - 69 - 800 * slope
        yield (f'.adaptive-movies .movie-column-{column} {{ left:{50 + 100*slope:.9g}%;'
               f'margin-left:{margin:.9g}dp; }}')
    yield (f'.adaptive-movies .movie-caption {{ left:{50 + 100*caption_slope:.9g}%;'
           f'margin-left:{252 - 400 - 800*caption_slope:.9g}dp; }}')
    yield '}'
    yield '@media (min-aspect-ratio: 16/9) {'
    for column in range(4):
        yield (f'.adaptive-movies .movie-column-{column} {{ left:50%;'
               f'margin-left:{-387 + column*212}dp; }}')
    yield '.adaptive-movies .movie-caption { left:50%;margin-left:-124.5dp; }'
    yield '}'


def _build_page(output, ui, images, page):
    gallery = page == 'moviePreviewWindow'
    path = output / f'layouts/{page}.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / f'layouts/{page}.xml')
    windows = {e.get('Name'): e for e in layout.iter('Window')}
    root = nodes['Root']
    for node in (root, nodes['di']):
        node.set('class', node.get('class') + ' fill-viewport')
    root.set('class', root.get('class') + ' adaptive-movies')
    if gallery:
        frame_layer(root, windows['Window17'], images, document)
        old_frame = {'zuoshang', 'shang', 'youxia', 'xia', 'zuoxia', 'zuozhong',
                     'youzhong', 'youshang'}
    else:
        old_frame = {'shang', 'zuo', 'you', 'xia'}
        # Playback uses one transparent frame, unlike the tiled gallery.
        ref = windows['Window2'].find("Property[@Name='olNormalImage']").get('Value')
        layer = ET.Element('div', {'class': 'widget movie-play-frame'})
        ET.SubElement(layer, 'img', {'src': images.sprite(ref), 'class': 'sprite normal'})
        root.insert(0, layer)

    rules = []
    states = {'normal': 'olNormalImage', 'hover': 'olHighlightImage',
              'pressed': 'olPushedImage', 'disabled': 'olDisabledImage'}
    for name, node in nodes.items():
        if name in old_frame:
            node.set('style', 'display:none;')
            for image in node.findall('img'):
                node.remove(image)
            continue
        # The runtime reparents and resizes the selection mask on hover.
        if name != 'ImgSelectMask':
            node.set('data-layout-owned', 'left top width height')
        if name in ('Root', 'di'):
            continue
        window = windows[name]
        props = {p.get('Name'): p.get('Value') for p in window.findall('Property')}
        for image in node.findall('img'):
            state = image.get('class').split()[-1]
            ref = props.get(states[state]) or props.get('olBackgroundImage')
            if ref and not ref.startswith('set:OiramLook '):
                image.set('src', images.sprite(ref))
        if name == 'ImgSelectMask':
            continue
        style = placement(window)
        if gallery and re.fullmatch(r'Img\d+', name):
            # Leave image ownership to the runtime for unlocked previews.
            column = (int(name[3:]) - 1) % 4
            node.set('class', node.get('class') + f' movie-column-{column}')
            style += f'margin-left:{-308.5 + column * 479/3:.9g}dp;'
        elif name == 'huitiaozi':
            node.set('class', node.get('class') + ' movie-caption')
            style += 'margin-left:-148dp;'
        elif gallery and name == 'BtnClose':
            style += 'left:100%;margin-left:-46dp;'
        elif name == 'anniukuang':
            style = 'left:100%;margin-left:-318dp;top:100%;margin-top:-91dp;width:317dp;height:91dp;'
        rules.append(f'.adaptive-movies [data-name="{name}"] {{ {style} }}')
    if gallery:
        rules.extend(gallery_rules())
    else:
        # Only the gallery extends vertically. Playback keeps the frame and
        # its controls on the same 600-unit strip when the window is tall.
        rules.extend([
            '.adaptive-movies.fill-viewport { top:50%;margin-top:-300dp;height:600dp; }',
            '.movie-play-frame { left:0;right:0;top:0;height:100%; }',
            '@media (min-aspect-ratio: 4/3) { .movie-play-frame { left:-1.5dp; } }',
        ])
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')


def build_movies(output, ui):
    images = PageImages(ui, output)
    for page in ('moviePreviewWindow', 'MoviePlayWindow'):
        _build_page(output, ui, images, page)
    return list(images.members.values())
