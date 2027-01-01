"""Native multi-aspect cast, introduction and quiz documents."""
import hashlib
from pathlib import Path
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_pages import PageImages, bind_scrollbar, frame_layer, placement
from adaptive_title import title_effects
from adaptive_dialogs import action_button_rules


_STATES = {'normal': 'olNormalImage', 'hover': 'olHighlightImage',
           'pressed': 'olPushedImage', 'disabled': 'olDisabledImage',
           'selected': 'olSelectedImage'}


def _quiz_plates(output, blanks, images):
    if not blanks:
        return {}
    plates = {}
    for i in (1, 2, 3):
        key = f'quizHD_anniu{i}'
        files = list(blanks.parent.glob(f'*/*_{key}.png'))
        if len(files) != 1:
            return {}
        plates[key] = files[0]
    for key, source in plates.items():
        member = f'buttons/{key}.tga'
        path = output / member
        path.parent.mkdir(exist_ok=True)
        with Image.open(source) as plate:
            plate.convert('RGBA').save(path)
        images.members[key] = dict(file=member, source=key, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return {key: '../' + images.members[key]['file'] for key in plates}


def build_info(output, ui, blanks=None, *, lisu=False):
    images = PageImages(ui, output)
    plates = _quiz_plates(output, blanks, images)
    for page in ('CastWindow', 'IntroductionWindow', 'PalTestWindow', 'TutorialWindow', 'xinshoujiaoxue'):
        tutorial = page in ('TutorialWindow', 'xinshoujiaoxue')
        path = output / 'layouts' / (page + '.rml')
        document = ET.parse(path)
        template = ET.parse(Path(__file__).resolve().parents[3] / 'assets/rmlui/layouts' / ('PalTestWindow.rml' if tutorial else path.name))
        canvas = document.find(".//div[@id='canvas']")
        canvas.set('class', 'viewport-canvas')
        nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
        layout = ET.parse(ui / 'layouts' / (page + '.xml'))
        windows = {e.get('Name'): e for e in layout.iter('Window')}
        for name in ('Root', 'di'):
            node = nodes[name]
            node.set('class', node.get('class') + ' fill-viewport')
            node.set('data-layout-owned', 'left top width height')
        root = nodes['Root']
        root.set('class', root.get('class') + ' adaptive-info')
        if tutorial:
            tint = nodes['di'].find('img')
            tint.set('src', images.sprite(windows['di'].find("Property[@Name='Image']").get('Value')))
        else:
            frame_layer(root, windows['Window2'], images, document)
        rules = []
        for name, node in nodes.items():
            if name in ('Root', 'di'):
                continue
            window = windows[name]
            bind_scrollbar(node, window, images)
            # The heading is in the HD corner. Keep shang as tab parent,
            # including the cast page's 134dp parent and -87dp child offsets.
            if name in ('youzhong', 'youxia', 'xia', 'zuozhong', 'zuoxia', 'shang'):
                node.set('data-layout-owned', 'image')
                for img in node.findall('img'):
                    node.remove(img)
                if name != 'shang':
                    node.set('style', 'display:none;')
                    continue
            rect = placement(window)
            if tutorial and name == 'PanelInfo':
                # TallGameplay centers the visible sheet independently of the tint.
                rect += 'top:50%;margin-top:-187.5dp;'
            if name == 'BtnClose':
                rect += 'left:auto;right:6dp;margin-left:0;'
            rules.append(f'.adaptive-info [data-name="{name}"] {{ {rect} }}')
            props = {p.get('Name'): p.get('Value') for p in window.findall('Property')}
            tab = not tutorial and node in list(nodes['shang']) and node.tag == 'button'
            confirm = name in ('BtnOk', 'quxiao') and bool(plates)
            for img in node.findall('img'):
                state = img.get('class').split()[-1]
                ref = props.get(_STATES[state])
                if not ref or ref.startswith('set:OiramLook '):
                    continue
                if tab:
                    # Reuse a blank plate from the native title. HD tabs use
                    # their highlighted variant when the panel is active.
                    src = f'../buttons/xindekaishi{ref[-1]}.tga'
                elif confirm:
                    src = plates[ref.split('image:')[1].replace('anniunew', 'anniu')]
                else:
                    src = images.sprite(ref)
                img.set('src', src)
                node.set('data-layout-owned', 'image')
            if tab or confirm:
                label_name = 'BtnOk' if confirm else name
                label = template.find(f".//*[@data-source-control='{label_name}']/span[@class='content']")
                node.find("span[@class='content']").text = label.text
                node.set('class', node.get('class') + (' info-confirm' if confirm else ' modern-button hd-tab'))
                node.set('data-layout-owned', 'image text-style')
        rules.extend([
            '.adaptive-info .hd-tab { font-size:23.75dp; color:#402714; }',
            '.adaptive-info .hd-tab .content { top:2.5dp; }',
            '.adaptive-info .hd-tab:disabled .disabled { image-color:#ffffffff; }',
            '.adaptive-info .hd-tab:hover .content, .adaptive-info .hd-tab:focus .content { color:#ea4807; }',
            '.adaptive-info .hd-tab:active .content { transform:translateY(3.75dp); }',
        ])
        if page == 'PalTestWindow' or tutorial:
            rules.extend(action_button_rules('.adaptive-info .info-confirm', lisu=lisu, wide=True))
        # RmlUi reads inline styles as raw text. Avoid XML-escaped child combinators.
        rules.extend(rule.replace('#main-menu.adaptive-title .hd-button', '.adaptive-info .hd-tab').replace(' > ', ' ')
                     for rule in title_effects())
        ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
        document.write(path, encoding='utf-8')
    return list(images.members.values())
