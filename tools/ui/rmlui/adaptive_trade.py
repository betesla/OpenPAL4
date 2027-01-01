"""Compile the 0.1.3 shop selector, inventory and comparison panels."""
import xml.etree.ElementTree as ET

from PIL import Image

from adaptive_dialogs import _frame, action_button_rules
from adaptive_magic import _source_uris
from adaptive_menu import piece, repeat, skin
from adaptive_pages import PageImages, placement
from adaptive_property import bind_inventory_list, save_unprinted
from project_paths import RMLUI_ASSETS


def _load(output, ui, page):
    path = output / 'layouts' / (page + '.rml')
    document = ET.parse(path)
    canvas = document.find(".//*[@id='canvas']")
    nodes = {n.get('data-name'): n for n in canvas.iter() if n.get('data-name')}
    hd = ET.parse(ui / 'layouts' / (page + '.xml'))
    windows = {w.get('Name'): w for w in hd.iter('Window')}
    nodes['Root'].set('data-layout-owned', 'left top width height')
    return path, document, canvas, nodes, windows


def _selector(output, ui, images):
    path, document, canvas, nodes, windows = _load(output, ui, 'TradeSelectWindow')
    canvas.set('class', 'viewport-canvas')
    # Only the trade sheet expands vertically in TallGameplay. The selector
    # keeps its original Y within the vertically centered 600dp dialogue area.
    nodes['Root'].set('style', 'left:0;top:50%;margin-top:-300dp;width:100%;height:600dp;')
    for name, node in nodes.items():
        if name == 'Root':
            continue
        window = windows[name]
        if name == 'PanelButton':
            _frame(node, window, images, 13, 13)
        else:
            skin(node, window, images)
        if name.startswith('Btn') or name == 'imgBottom':
            # The presenter compacts the available rows. Use direct local
            # offsets so SetPosition never adds a second copy of a margin.
            rect = window.find("Property[@Name='UnifiedAreaRect']").get('Value')
            x, y, r, b = [float(pair.split(',')[1]) for pair in rect[2:-2].split('},{')]
            node.set('style', f'left:{x:g}dp;top:{y:g}dp;width:{r-x:g}dp;height:{b-y:g}dp;')
        else:
            node.set('style', placement(window))
    document.write(path, encoding='utf-8')


def _plates(images, blanks):
    # The artwork catalog contains clean copies of the two seals, action
    # buttons and the attribute panel, including the 级 position on its rail.
    archive = blanks.resolve().parent.parent
    shop = archive / '07 商店与帮助'
    groups = [
        (blanks.parent / '问答与确认', 'biaoti20', ('quizHD_anniu1', 'quizHD_anniu2', 'quizHD_anniu3')),
        (shop / '商店面板与按钮', 'maimai0', ('anniu21', 'anniu22', 'anniut', 'mai', 'mai2')),
        (shop / '装备角色栏', 'gy0', ('he',)),
    ]
    for folder, sheet, keys in groups:
        for key in keys:
            paths = list(folder.glob(f'*_{key}.png'))
            if len(paths) != 1:
                raise ValueError(f'Expected one blank for {sheet}/{key} in {folder}')
            path = paths[0]
            with Image.open(path) as plate:
                save_unprinted(images, f'set:{sheet} image:{key}', plate.convert('RGBA'))


def _portraits(nodes, images, source, rules):
    # The shop chooses party order, alternate costumes and eligibility tint
    # dynamically. Match the portrait selected by the controller; a source
    # image from any other set remains visible as-is.
    uris = _source_uris(source)
    rules.append('.adaptive-trade .shop-portrait { display:none; }')
    for key in ('tou1bb', 'tou1bb_2', 'tou2bb', 'tou2bb_2', 'tou3bb', 'tou4bb', 'tou4bb_2'):
        selector = f'.adaptive-trade .normal[src="{uris[key]}"]'
        rules.append(f'{selector} {{ opacity:0; }}')
        rules.append(f'{selector} ~ .shop-{key} {{ display:block; }}')
        for slot in range(1, 5):
            ET.SubElement(nodes[f'ImageRole{slot}'], 'img', {
                'class': f'sprite shop-portrait shop-{key}',
                'src': images.sprite('set:gy0 image:' + key)})


def _edges(nodes, windows, images):
    # The HD layout adds a tiled top rule and bottom rail. The frame on the
    # right has a different continuation strip on the equipment page.
    top = nodes['shang']
    top[:] = []
    top.set('data-layout-owned', 'image')
    parent = nodes['Root']
    parent.remove(top)
    parent.insert(list(parent).index(nodes['zuoshang']), top)
    repeat(top, windows['TopBand'], images, 'left:0;top:0;width:100%;height:100%;')
    rail = ET.SubElement(parent, 'div', {'class': 'widget',
                         'style': 'left:0;bottom:0;width:100%;height:20dp;'})
    piece(rail, windows['MenuLeft'], images, 'left:0;top:0;width:31.6666667dp;height:100%;')
    repeat(rail, windows['MenuBand'], images, 'left:31.6666667dp;right:0;top:0;height:100%;')
    for parent, name in [('daoju', 'ShopItemFill'), ('daoju', 'ShopEdgeFill'),
                         ('WindowRoleState', 'ShopEquipFill')]:
        window = windows[name]
        rect = window.find("Property[@Name='UnifiedAreaRect']").get('Value')
        left, top, right, bottom = [float(pair.split(',')[1]) for pair in rect[2:-2].split('},{')]
        strip = ET.SubElement(nodes[parent], 'div', {'class': 'widget trade-extension',
            'style': f'left:{left:g}dp;top:{top:g}dp;width:{right-left:g}dp;bottom:{-bottom:g}dp;'})
        piece(strip, window, images, 'left:0;top:0;width:100%;height:100%;')


def build_trade(output, ui, blanks, source, *, lisu=False):
    images = PageImages(ui, output)
    _selector(output, ui, images)
    _plates(images, blanks)
    path, document, canvas, nodes, windows = _load(output, ui, 'TradeWindow')
    # Use the same authored copy as the stock renderer. The HD variant only
    # replaces backgrounds, effects and geometry.
    template = ET.parse(RMLUI_ASSETS / 'layouts' / path.name)
    labels = {n.get('data-source-control'): n.findall('span')
              for n in template.iter() if n.get('data-source-control')}
    # The centered marker also disables the compatibility shim for legacy
    # 800x600 RML documents in ControlPageView::UpgradeViewport.
    canvas.set('class', 'viewport-canvas trade-viewport-centered')
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-trade')
    # adaptive_pages::Apply moves whole panels. Keep all nested controls in
    # their local 0.1.3 rectangles, including the arrow and price hit regions.
    sheet = {'ditu': 21, 'dt2': 21, 'ditu3': 338, 'ditu6': 369,
             'StaticBuy': 263, 'StaticSell': 263}
    side = 'left:auto;right:0;top:0;width:108dp;height:100%;'
    geometry = {
        'Root': 'left:0;top:0;width:100%;height:100%;',
        'daoju': side, 'WindowRoleState': side,
        'youzhong': 'left:0;top:0;bottom:17dp;width:24dp;height:auto;',
        'shang': 'left:70dp;top:0;right:-2dp;width:auto;height:3dp;',
        'ditu5': 'left:0;top:auto;bottom:-1dp;width:100%;height:102dp;',
        'kuang': 'left:0;top:55dp;width:100%;height:39dp;',
        'di': 'left:0;top:0;width:100%;height:102dp;',
        'tiao': 'left:0;top:85dp;right:65dp;width:auto;height:17dp;',
    }
    rules = ['''
.adaptive-trade .trade-mode-caption {
    position:absolute; left:13dp; top:-2dp; width:100%; height:100%;
    font-family:pal4-libian; font-size:83dp; line-height:118dp; color:#002356;
    text-align:center; white-space:pre; pointer-events:none;
}
.adaptive-trade .trade-mode-sell { color:#840300; }
.adaptive-trade .trade-attribute-label, .adaptive-trade .trade-panel-level {
    position:absolute; left:45dp; width:22dp; height:18dp; text-align:center;
    font-family:pal4-libian; font-size:16dp; line-height:18dp; color:#ffe24a;
    white-space:pre; pointer-events:none; font-effect:relative-outline(1.3 24 #000000);
}
.adaptive-trade .trade-panel-level {
    left:58dp; top:91dp; font-size:14dp; color:#ffffea; font-effect:none;
}
.adaptive-trade .trade-level .content { line-height:14dp; text-align:center; }
.adaptive-trade .trade-money .content { line-height:20dp; white-space:pre; }
.adaptive-trade .baked-text.caption-lilac {
    font-weight:500; font-size:17dp; letter-spacing:0.5dp; line-height:17dp; color:#211f4f;
    font-effect:relative-outline(2 25 #fffdfb), vertical-gradient(#38376b #19183e #211f4f 0.55 1);
}
''']
    rules.extend(action_button_rules('.adaptive-trade .trade-text-button', lisu=lisu, wide=True))
    for name, node in nodes.items():
        window = windows[name]
        style = geometry[name] if name in geometry else placement(window)
        if name in sheet:
            style += f'left:50%;margin-left:{sheet[name]-400}dp;'
        node.set('style', style)
        if name == 'List':
            bind_inventory_list(node, window, images)
            node.set('data-skin-equipped', images.sprite('set:gy0 image:equiped'))
            for stem in ('sanjiaozuo', 'sanjiaoyou'):
                for state in ('1', '2', '3'):
                    key = stem + state
                    node.set('data-skin-' + key, images.sprite('set:gy0 image:' + key))
        elif name == 'shang':
            continue
        elif node.find('img') is not None:
            skin(node, window, images)
            disabled = node.find("img[@class='sprite disabled']")
            if disabled is not None and name not in ('BtnOk', 'BtnCancel'):
                disabled.set('src', images.sprite(window.find("Property[@Name='olDisabledImage']").get('Value')))
        if name in ('BtnOk', 'BtnCancel'):
            node.set('data-layout-owned', 'image text-style')
            node.set('class', node.get('class') + ' text-button trade-text-button')
            node.find("span[@class='content']").text = labels[name][0].text
            node.find("img[@class='sprite disabled']").set('src', node.find("img[@class='sprite pressed']").get('src'))
        elif name in ('StaticBuy', 'StaticSell'):
            node.set('data-layout-owned', 'image text-style')
            node.remove(node.find("span[@class='content']"))
            node.extend(labels[name])
        elif name.startswith('Icon'):
            node.set('data-layout-owned', 'image')
            for row, label in enumerate(labels[name]):
                if 'trade-attribute-label' in label.get('class').split():
                    label.set('style', f'top:{3.5+row*16.875:g}dp;')
                node.append(label)
        elif name.startswith('StaticLevel'):
            node.set('class', node.get('class') + ' trade-level')
        elif name in ('StaticMoney', 'StaticNeedMoney'):
            node.set('class', node.get('class') + ' trade-money')
    _portraits(nodes, images, source, rules)
    _edges(nodes, windows, images)
    ET.SubElement(document.find('head'), 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
