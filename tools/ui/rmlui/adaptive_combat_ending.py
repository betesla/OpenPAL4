"""Compile the multi-aspect score rail, four role slots and reward bands."""
import hashlib
import xml.etree.ElementTree as ET
from PIL import Image

from adaptive_combat_state import _keys, _plate
from adaptive_dialogs import _frame
from adaptive_menu import skin, source_image
from adaptive_pages import PageImages


def _score_rail(node, window, images):
    # The HD artwork includes the end caps and the rank medallion. Stretch
    # only the flat centre, so the disc stays under the live rank at any width.
    ref = source_image(window)
    _, _, rail = images.crop(ref)
    if rail.size != (1921, 225):
        raise ValueError(f'Unexpected combat score rail size: {rail.size}')
    node.remove(node.find('img'))
    for index, (start, stop, style) in enumerate((
        (0, 360, 'left:0;width:200dp;'),
        (360, 1885, 'left:200dp;right:20dp;'),
        (1885, 1921, 'right:0;width:20dp;'),
    )):
        member = f'skins/hd-ending-rail-{index}.tga'
        file = images.output / member
        piece = rail.crop((start, 0, stop, rail.height))
        # All 1525 centre columns in the HD release are identical. Store a
        # narrow strip, but keep the full crop for artwork with a pattern.
        if index == 1:
            column = piece.crop((0, 0, 1, piece.height))
            if column.resize(piece.size, Image.Resampling.NEAREST).tobytes() == piece.tobytes():
                piece = piece.crop((0, 0, 8, piece.height))
        piece.save(file)
        images.members[member] = dict(file=member, source=ref, sha256=hashlib.sha256(file.read_bytes()).hexdigest())
        box = ET.Element('div', {'class': 'frame ending-rail-piece', 'style': style + 'top:0;height:100%;'})
        ET.SubElement(box, 'img', src='../' + member, style='width:100%;height:100%;')
        node.insert(index, box)


def _result_sprites(images):
    # Transient banners and rank seals are drawn before the rewards layout.
    for name in ('zhangdoushengli', 'zhangdoushibai', 'tedeng2', 'yideng2', 'erdeng2', 'sandeng2',
                 'mianyi', 'luokong', 'fangji'):
        ref = f'set:zi0 image:{name}'
        member = f'skins/result-zi0-{name}.tga'
        path = images.output / member
        images.crop(ref)[2].save(path)
        images.members[member] = dict(file=member, source=ref, sha256=hashlib.sha256(path.read_bytes()).hexdigest())


def build_combat_ending(output, ui, source, blanks, *, simhei=False):
    path = output / 'layouts/CombatEndingWindow.rml'
    doc = ET.parse(path)
    canvas = doc.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {n.get('data-name'): n for n in canvas.iter() if n.get('data-name')}
    layout = ET.parse(ui / 'layouts/CombatEndingWindow.xml')
    hd = {w.get('Name'): w for w in layout.iter('Window')}
    images = PageImages(ui, output)
    _result_sprites(images)
    root = nodes['Root']
    root.set('data-layout-owned', 'left top width height')
    root.set('class', root.get('class') + ' fill-viewport')
    _score_rail(nodes['PanelScoreLv'], hd['PanelScoreLv'], images)
    # The new rail already contains the backing for the independent score text.
    mark = nodes['PanelScoreMark']
    mark.remove(mark.find('img'))
    for key in ('PanelScoreMark', 'PanelScoreLv'):
        nodes[key].set('data-layout-owned', 'left width height image')
    for key in ('StaticScoreMark', 'PanelMoney'):
        nodes[key].set('data-layout-owned', 'left')
    # Keep vertical positions and the drop list height under task control.
    for key in ('zuo', 'PanelProp'):
        _frame(nodes[key], hd[key], images, 2.222222, 16.666667)
    _frame(nodes['PanelPrize'], hd['PanelPrize'], images, 44, 22)
    nodes['PanelProp'].set('data-layout-owned', 'left image')
    nodes['PanelPrize'].set('data-layout-owned', 'left image')

    folder = blanks.resolve().parents[1] / '08 战斗/面板与边框'
    plate = _plate(images, folder, 'zhangdoutouxiangkuang')
    for key, crop in _keys(source, 'gy', ('tou1', 'tou2', 'tou3', 'tou4')):
        root.set('data-hud-' + crop, images.sprite(f'set:gy0 image:{key}'))
    for slot in range(4):
        card = nodes[f'PanelRole{slot}']
        card.set('data-layout-owned', 'left width height image')
        card.find('img').set('src', plate)
        for i, text in enumerate('精气神'):
            ET.SubElement(card, 'span', {'class': 'ending-stat', 'style': f'top:{39.75+i*25}dp;'}).text = text
        level = nodes[f'StaticName{slot}']
        level.set('class', level.get('class') + ' ending-level-number')
        for stem in ('ImgRole', 'ImgHp', 'ImgRage', 'ImgMp'):
            name = stem + str(slot)
            skin(nodes[name], hd[name], images)

    rules = '''
        #canvas [data-name="PanelScoreLv"] { left:0; width:100%; height:125dp; }
        #canvas [data-name="PanelScoreMark"] { left:0; width:100%; height:29dp; }
        #canvas [data-name="StaticScoreMark"] { left:50%; margin-left:-275.5dp; }
        #canvas [data-name="PanelMoney"], #canvas [data-name="PanelProp"],
        #canvas [data-name="PanelPrize"] { left:50%; margin-left:-199.5dp; }
        #canvas .ending-actor-caption .content, #canvas .ending-level-label {
            font-family:pal4-libian; font-size:18dp; font-weight:normal; color:#000000;
            font-effect:relative-outline(1.7 27 #fffdfb);
        }
        #canvas .ending-level-number { left:101dp; width:26dp; top:11dp; text-align:center; line-height:16dp; }
        #canvas .ending-stat {
            position:absolute; left:67.5dp; width:20dp; height:20dp; line-height:20dp; text-align:center;
            font-family:STAT_FONT; font-size:13.5dp; color:#060b13; font-effect:relative-outline(2.08 54 #eaffff);
            pointer-events:none; z-index:2;
        }
        #canvas .ending-rank-caption {
            font-size:44dp; font-weight:600; color:#240d00; font-effect:relative-outline(2.25 84 #ffff00);
        }
        #canvas .ending-list-caption {
            font-size:18dp; font-weight:500; letter-spacing:-0.9dp;
            transform-origin:50% 50%; transform:scaleY(0.88);
        }
    '''.replace('STAT_FONT', 'pal4-simhei' if simhei else 'pal4-system')
    ET.SubElement(doc.find('head'), 'style').text = rules
    doc.write(path, encoding='utf-8')

    return list(images.members.values())


def build_combat_hints(output, ui):
    images = PageImages(ui, output)
    # Ordinary messages and the four level-up notices share this frame.
    path = output / 'layouts/CombathintWindow.rml'
    doc = ET.parse(path)
    doc.find(".//*[@id='canvas']").set('class', 'viewport-canvas')
    frame = doc.find(".//*[@data-name='ImgFrame']")
    layout = ET.parse(ui / 'layouts/CombathintWindow.xml')
    _frame(frame, layout.find(".//Window[@Name='ImgFrame']"), images, 45, 25, bottom=14)
    doc.write(path, encoding='utf-8')

    path = output / 'layouts/Combathint2Window.rml'
    doc = ET.parse(path)
    doc.find(".//*[@id='canvas']").set('class', 'viewport-canvas')
    panel = doc.find(".//*[@data-name='StaticPanel']")
    layout = ET.parse(ui / 'layouts/Combathint2Window.xml')
    skin(panel, layout.find(".//Window[@Name='StaticPanel']"), images)
    panel.set('data-layout-owned', 'image')
    # StaticText starts at y=11 inside the 44dp plate. Centre its 20dp line
    # and compensate for the 13dp SystemBold face's 0.6dp ink offset.
    ET.SubElement(doc.find('head'), 'style').text = '''
        #canvas [data-name="StaticText"] .content {
            white-space:pre; text-align:center; line-height:20dp; top:1.6dp;
        }
    '''
    doc.write(path, encoding='utf-8')
    return list(images.members.values())
