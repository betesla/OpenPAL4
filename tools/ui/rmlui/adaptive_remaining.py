"""Adaptive gameplay selectors and both sides of the poetry board."""
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw

from adaptive_combat_state import _keys
from adaptive_dialogs import _frame
from adaptive_menu import skin
from adaptive_pages import PageImages, placement
from adaptive_property import save_unprinted
from adaptive_trade import _load


def _dialogue(output, ui, images, page):
    path, document, canvas, nodes, windows = _load(output, ui, page)
    canvas.set('class', 'viewport-canvas')
    nodes['Root'].set('style', 'left:0;top:50%;margin-top:-300dp;width:100%;height:600dp;')
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = windows[name]
        if name == 'PanelButton':
            _frame(node, window, images, 13, 13)
        else:
            skin(node, window, images)
        # The inn presenter shortens the list and moves its bottom edge.
        # Preserve the original local dp offsets on those movable controls.
        if name in ('FrameTradeSelector', 'Poetry') or name.startswith('dihuawen'):
            node.set('style', placement(window))
    # An embedded CSS child combinator is escaped as &gt; by ElementTree.
    for style in document.findall('./head/style'):
        if style.text and '.sprite.poetry-glyph' in style.text:
            style.text = style.text.replace('.widget > .sprite.poetry-glyph', '#canvas .sprite.poetry-glyph')
    document.write(path, encoding='utf-8')


def _stat_plate(images):
    # Use the unprinted medallions already prepared by the battle HUD. Keep
    # the original bars and their offsets for the selector's live fill images.
    ref = 'set:gy0 image:jqs'
    _, _, plate = images.crop(ref)
    with Image.open(images.output / 'skins/hd-combat-state-zhangdoutouxiangkuang.tga') as blank:
        mask = Image.new('L', (80, 80))
        ImageDraw.Draw(mask).ellipse((1, 1, 78, 78), fill=255)
        for row in range(3):
            y = 158 + 100 * row
            icon = blank.crop((270, y, 350, y + 80))
            icon.putalpha(mask)
            plate.alpha_composite(icon.resize((36, 36), Image.Resampling.LANCZOS), (29, 9 + 45 * row))
    save_unprinted(images, ref, plate)


def _popup(output, ui, images):
    path, document, canvas, nodes, windows = _load(output, ui, 'menuWindow')
    canvas.set('class', 'viewport-canvas')
    # PopupMenuView snapshots the original dp metrics before presentation.
    # The expanded hit plane should include the margins on either axis.
    nodes['Root'].set('data-layout-owned', 'width height')
    _frame(nodes['PanelMenu'], windows['PanelMenu'], images, 17, 17)
    skin(nodes['BtnModel'], windows['BtnModel'], images)
    document.write(path, encoding='utf-8')


def _targets(output, ui, images, source, simhei):
    path, document, canvas, nodes, windows = _load(output, ui, 'RoleSelectorWindow')
    canvas.set('class', 'viewport-canvas')
    root = nodes['Root']
    root.set('style', 'left:0;top:0;width:100%;height:100%;')
    # Keep the original 13,69 offset within the centered gameplay rectangle.
    # RoleSelectorView reads the local child geometry to compact the roster.
    nodes['RoleSelector'].set('style', 'left:50%;top:50%;margin-left:-387dp;margin-top:-231dp;width:673dp;height:400dp;')
    nodes['PanelClose'].set('style', 'height:59dp;')
    for key, crop in _keys(source, 'kuang', ('tianhe2', 'lingsha2', 'mengli2', 'ziying2')):
        root.set('data-hud-' + crop, images.sprite(f'set:kuang0 image:{key}'))
    _stat_plate(images)
    for name, node in nodes.items():
        if name != 'Root':
            skin(node, windows[name], images)
    # The fourth card's cyan fill has a legacy preview value of 9999/9999.
    # Only StaticRage3 receives the live amount; the bar itself is graphic.
    for content in nodes['ImgRage3'].findall("span[@class='content']"):
        content.text = None
    for slot in range(4):
        for row, label in enumerate('精气神'):
            ET.SubElement(nodes[f'StaticRoleState{slot}'], 'span', {
                'class': 'target-stat', 'style': f'top:{4.5 + 25 * row}dp;'
            }).text = label
    ET.SubElement(document.find('head'), 'style').text = '''
        #canvas .target-stat { position:absolute; left:16dp; width:20dp; height:20dp;
            line-height:20dp; text-align:center; white-space:pre; pointer-events:none;
            z-index:2; font-family:STAT_FONT; font-size:13.5dp; color:#060b13;
            font-effect:relative-outline(2.08 54 #eaffff); }
    '''.replace('STAT_FONT', 'pal4-simhei' if simhei else 'pal4-system')
    document.write(path, encoding='utf-8')


def build_remaining(output, ui, source, *, simhei=False):
    images = PageImages(ui, output)
    for page in ('SettleSelectWindow', 'PoetryWindow0', 'PoetryWindow1'):
        _dialogue(output, ui, images, page)
    _popup(output, ui, images)
    _targets(output, ui, images, source, simhei)
    return list(images.members.values())
