"""Compile the two common prompt layouts with live text and scalable skins."""
import hashlib
from pathlib import Path
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_pages import PageImages


def _button_plates(output, blanks, images):
    # Accept a standalone sheet alongside the title plates, or its original
    # location in the local HD art workspace.
    source = blanks / 'confirm.png'
    if not source.is_file():
        source = next((folder / 'aither-widescreen-hd-redrawn/assets/redrawn-ui/confirm.png'
                       for folder in blanks.resolve().parents if folder.name == 'mods'), source)
    if not source.is_file():
        raise ValueError('Place the three-state HD redrawn-ui/confirm.png sheet in ' + str(blanks))
    with Image.open(source) as sheet:
        sheet = sheet.convert('RGBA')
    paths = []
    for index in range(3):
        tile = sheet.crop((sheet.width * index // 3, 0, sheet.width * (index+1) // 3, sheet.height))
        bounds = tile.getchannel('A').point(lambda a: 255 if a > 125 else 0).getbbox()
        if not bounds:
            raise ValueError(f'Empty confirmation plate {index}')
        # Same silhouette registration as prepare_confirm_variants.py.
        plate = tile.crop(bounds).resize((240, 104), Image.Resampling.LANCZOS)
        member = f'skins/hd-prompt-{index}.tga'
        path = output / member
        plate.save(path)
        images.members[member] = dict(file=member, source=f'confirm.png#{index}',
                                      sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        paths.append('../' + member)
    return paths


def _frame(node, window, images, width, height, *, bottom=None):
    # The game changes height after laying out rich text. Only the central
    # row and column stretch; corners retain their original logical size.
    props = {p.get('Name'): p.get('Value') for p in window.findall('Property')}
    for child in list(node):
        if child.tag == 'img' or 'frame' in child.get('class', '').split():
            node.remove(child)
    node.set('data-layout-owned', 'image')
    parts = ('TopLeftFrameImage', 'TopFrameImage', 'TopRightFrameImage',
             'LeftFrameImage', 'Image', 'RightFrameImage',
             'BottomLeftFrameImage', 'BottomFrameImage', 'BottomRightFrameImage')
    xs = (f'left:0;width:{width}dp;', f'left:{width}dp;right:{width}dp;', f'right:0;width:{width}dp;')
    if bottom is None:
        bottom = height
    ys = (f'top:0;height:{height}dp;', f'top:{height}dp;bottom:{bottom}dp;', f'bottom:0;height:{bottom}dp;')
    for i, key in enumerate(parts):
        box = ET.Element('div', {'class': 'frame', 'style': xs[i % 3] + ys[i // 3]})
        ET.SubElement(box, 'img', src=images.sprite(props[key]),
                      style='position:absolute;left:0;top:0;width:100%;height:100%;pointer-events:none;image-color:#dfdfdfff;')
        node.insert(i, box)


def build_hints(output, ui):
    images = PageImages(ui, output)
    # Keep the two original sets of corner insets. The game measures the
    # translated text and resizes ImgFrame each time a hint is shown.
    for page, width, height in (('hintWindow', 11, 9), ('minimaphintWindow', 4, 4)):
        path = output / 'layouts' / (page + '.rml')
        document = ET.parse(path)
        canvas = document.find(".//div[@id='canvas']")
        canvas.set('class', 'viewport-canvas')
        frame = canvas.find(".//*[@data-name='ImgFrame']")
        layout = ET.parse(ui / 'layouts' / (page + '.xml'))
        _frame(frame, layout.find(".//Window[@Name='ImgFrame']"), images, width, height)
        document.write(path, encoding='utf-8')
    return list(images.members.values())


def action_button_rules(button, *, lisu=False, wide=False):
    """Shared live lettering for short prompts and wide jade action buttons."""
    family = 'pal4-lisu' if lisu else 'pal4-libian'
    size, height, spacing = (21, 33, 13) if wide else (18, 26, 9)
    top = 0 if wide or not lisu else -1
    yield (f'{button} .content {{ font-family:{family}; z-index:5; '
           f'font-size:{size}dp; line-height:{height}dp; letter-spacing:{spacing}dp; text-align:center; '
           f'white-space:pre; left:{spacing/2:g}dp; top:{top}dp; }}')
    motion = '1dp,1dp' if wide else '1.75dp,2dp'
    yield f'{button}:active .content {{ transform:translate({motion}); }}'
    states = (
        (('',), '#47ffff #08cbd8 #16fbfc' if wide else '#cffff5 #029daa #40fbea', '#40fbea'),
        ((':hover', ':focus'), '#fff965 #ffc400 #fff900' if wide else '#fffcce #b68f35 #ffed8c', '#ffed8c'),
        ((':active',), '#ffe879 #f28000 #ffb609' if wide else '#cfdeff #5873a4 #8dabeb', '#8dabeb'),
        ((':disabled',), '#cfdeff #5873a4 #8dabeb', '#8dabeb'),
    )
    # A 1dp rim and a 2dp drop at 800x600. Only the shadow needs
    # whole-pixel offsets. Relief modulates the ink within each stroke.
    for offset in range(1, 17):
        if offset > 1:
            yield f'@media (min-resolution: {(offset-.5)/2:g}x) {{'
        for variants, gradient, ink in states:
            selector = ','.join(f'{button}{v} .content' for v in variants)
            yield (f'{selector} {{ color:{ink}; font-effect:'
                   f'glow({(offset+1)//2}px 0px {max(1,round(.35*offset))}px {offset}px #09232e87), '
                   f'relative-outline(1.08 {size} #050914), vertical-gradient({gradient} 0.5 1 0.54); }}')
        if offset > 1:
            yield '}'


def build_dialogs(output, ui, blanks, *, lisu=False):
    images = PageImages(ui, output)
    plates = _button_plates(output, blanks, images)
    for page in ('CommonDialog', 'CommonDialog2'):
        path = output / 'layouts' / (page + '.rml')
        document = ET.parse(path)
        layout = ET.parse(ui / 'layouts' / (page + '.xml'))
        windows = {w.get('Name'): w for w in layout.iter('Window')}
        canvas = document.find(".//div[@id='canvas']")
        nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
        canvas.set('class', 'viewport-canvas')
        root = nodes['Root']
        canvas.remove(root)
        # Center horizontally even for the trade prompt, which supplies an
        # explicit X. Preserve the game's vertical anchors and the DP geometry
        # contract for pointer and keyboard navigation.
        anchor = ET.SubElement(canvas, 'div', {'class': 'widget',
            'style': 'left:50%;top:50%;margin-left:-400dp;margin-top:-300dp;width:0;height:0;'})
        anchor.append(root)
        width = 273 if page == 'CommonDialog' else 285
        root.set('class', root.get('class') + ' adaptive-prompt')
        root.set('data-layout-owned', 'left width')
        rules = [f'.widget.adaptive-prompt {{ left:{400-width/2:g}dp; width:{width}dp; }}']
        for name, size in (('FrameMessage', 17), ('FrameButton', 13)):
            _frame(nodes[name], windows[name], images, size, size)
        template = ET.parse(Path(__file__).resolve().parents[3] / 'assets/rmlui/layouts' / path.name)
        for name in ('BtYes', 'BtNo', 'BtOk'):
            if name not in nodes:
                continue
            button = nodes[name]
            button.set('class', button.get('class') + ' hd-prompt-button')
            button.set('data-layout-owned', 'image text-style')
            button.find("span[@class='content']").text = template.find(
                f".//*[@data-source-control='{name}']/span[@class='content']").text
            for img in button.findall('img'):
                state = img.get('class').split()[-1]
                img.set('src', plates[{'normal': 0, 'hover': 1, 'pressed': 2, 'disabled': 2}[state]])
        rules.extend(action_button_rules('.adaptive-prompt .hd-prompt-button', lisu=lisu))
        ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
        document.write(path, encoding='utf-8')
    return list(images.members.values())
