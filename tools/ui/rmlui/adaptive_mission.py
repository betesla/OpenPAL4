"""Mission and story panes from the multi-aspect 0.1.3 menu."""
import hashlib
import re
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_menu import skin, source_image
from adaptive_pages import PageImages, placement
from adaptive_property import bind_category, bind_inventory_list, bind_sidebar


def _quest_art(node, images, folder):
    """Index optional illustrations by the file key supplied by the mission database."""
    if not folder.is_dir():
        return
    seen = {}
    for source in sorted(folder.iterdir()):
        if not source.is_file() or not re.fullmatch(r'[A-Za-z0-9_-]+\.png', source.name, re.I):
            continue
        key = source.stem.lower()
        digest = hashlib.sha256(source.read_bytes()).digest()
        if digest not in seen:
            member = f'skins/hd-quest-{key}.tga'
            path = images.output / member
            with Image.open(source) as image:
                image.convert('RGBA').save(path)
            images.members[member] = dict(file=member, source='quest/' + source.name,
                                          sha256=hashlib.sha256(path.read_bytes()).hexdigest())
            seen[digest] = '../' + member
        # Keep one dynamic image. Hidden chapters must not preload every atlas.
        node.set('data-quest-' + key, seen[digest])


def build_mission(output, ui, blanks=None):
    path = output / 'layouts/MissionWindow.rml'
    document = ET.parse(path)
    head = document.find('head')
    ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/MissionWindow.xml')
    windows = {w.get('Name'): w for w in layout.iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-mission')
    root.set('data-layout-owned', 'left top width height')
    flourish = windows['AitherLeftFlourish']
    root.insert(0, ET.Element('img', src=images.sprite(source_image(flourish)),
                              style='position:absolute;pointer-events:none;' + placement(flourish)))
    # The release repositions only the four top-level panes relative to the
    # centre. Its side title, category buttons and flourish stay on the edges.
    panel_x = {'PanelPicture': 39, 'PanelDesc': 37, 'PanelScenario': 8, 'ListWindow': 338}
    rules = ['''
#canvas .adaptive-mission { left:0; top:0; width:100%; height:523dp; }
.adaptive-mission .hd-category:active .selected { display:none; }
.adaptive-mission .hd-category:active .pressed { display:block; }
''']
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = windows[name]
        rect = placement(window)
        if name in panel_x:
            rect += f'left:50%;margin-left:{panel_x[name]-400}dp;'
        rules.append(f'.adaptive-mission [data-name="{name}"] {{ {rect} }}')
        if name in ('List', 'ListStory'):
            bind_inventory_list(node, window, images)
            if name == 'ListStory':
                node.set('data-skin-chapter-line', images.sprite('set:gy0 image:fenglanxian'))
                brush = window.find("Property[@Name='olSelectionBrushImage']")
                node.set('data-skin-olselectionbrushimage', images.sprite(brush.get('Value')))
        elif name == 'ImgMission':
            _quest_art(node, images, ui / 'quest')
        elif name == 'zj':
            bind_sidebar(node, images, blanks, document)
        elif node.find('img') is not None:
            skin(node, window, images)
            node.set('data-layout-owned', 'image')
            if name in ('BtnMission', 'BtnScenario'):
                bind_category(node, window, images, ui)
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
