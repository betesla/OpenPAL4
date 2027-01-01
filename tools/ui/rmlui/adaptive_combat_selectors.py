"""Combat item, magic and stunt selectors, anchored to the adaptive wheel."""
import hashlib
import xml.etree.ElementTree as ET
from PIL import Image, ImageFont

from adaptive_combat_commands import combat_label, combat_plate
from adaptive_menu import skin
from adaptive_pages import PageImages, placement
from adaptive_property import bind_inventory_list


_BADGES = {'Magic': ('术', 51), 'Stunt': ('技', 51), 'Property': ('物', 52)}
_TABS = {'BtnWater': '水', 'BtnFire': '火', 'BtnThunder': '雷', 'BtnAir': '风', 'BtnEarth': '土',
         'BtnCure': '恢复', 'BtnAuxiliary': '辅助', 'BtnAttackable': '攻击'}
_STATES = {'normal': 1, 'hover': 2, 'pressed': 3, 'selected': 3, 'disabled': 4}
# Normal and hover ink centres in the shipping 76x88 atlas. Selected
# and disabled discs retain the earlier 30px / 58px centres.
_CENTRES = {'风': (56, 54), '火': (55, 53), '雷': (56.5, 55), '水': (55, 54), '土': (57, 55.5)}


def _item_rules(tab, label, font):
    # Fit one face across all states to the final HD ink bounds at 1.8x.
    mask, (x, y) = font.getmask2(label, mode='L', anchor='ls')
    left, top, right, bottom = mask.getbbox()
    ascent, descent = font.getmetrics()
    attack = label == '攻击'
    states = (
        (('',), 43, 27 if attack else 28.5, 56.8 if attack else 57.2, 1.72, '#ffffff'),
        ((':hover', ':focus'), 44, 28.5 if attack else 30, 55, 1.72, '#ffffff'),
        ((':active', '.chosen'), 44, 26.5, 30, 1.3, '#ffffdc'),
        ((':disabled',), 44, 26.5, 57.5, 1.3, '#649493'),
    )
    for index, (states_for_rule, w, h, cy, rim, edge) in enumerate(states):
        # Choose the em from the ink height. Condense only the label itself,
        # around its centre, leaving both the plate and input geometry intact.
        sy = h / (bottom - top)
        sx = w / (right - left)
        ratio = sx / sy
        em = font.size * sy / 1.8
        dx = (font.getlength(label) - left - right - 2*x) * sx / 3.6
        dy = (descent - ascent - top - bottom - 2*y) * sy / 3.6
        selector = ','.join(f'{tab}{state} .content' for state in states_for_rule)
        effect = f'relative-outline({rim} {em*1.8:.4f} {edge} #00000000 {ratio:.6f})'
        if index < 2:
            effect += ', ' + _GRADIENTS[index]
        yield (f'{selector} {{ width:60dp; height:{em:.4f}dp; font-size:{em:.4f}dp; line-height:{em:.4f}dp; '
               f'left:{21-30+dx:.4f}dp; top:{cy/1.8-em/2+dy:.4f}dp; margin-top:0; '
               f'transform-origin:50% 50%; transform:scaleX({ratio:.6f}); font-effect:{effect}; }}')


_GRADIENTS = ('vertical-gradient(#009ea0 #00be78 #001325 0.35 0.84)',
              'vertical-gradient(#00e1b4 #00e891 #00b44d 0.40 0.88)')


def _badge_plate(images, folder, files):
    # Wheel buttons have cutouts for the surrounding leaves. The stand-alone
    # selector badge uses the uncut disc from the same sheet (24-refine).
    master = next((p for p in (folder / 'panel.png',
                   *(d / 'inventory/16-combat/draw/panel.png' for d in folder.parents)) if p.is_file()), None)
    if not master:
        # The centre button is the only complete circle in the wheel export.
        return combat_plate(images, files, 'zhangdou2')
    member = 'skins/hd-combat-selector-disc.tga'
    path = images.output / member
    with Image.open(master) as source:
        disc = source.convert('RGBA').crop((717, 17, 954, 257))
        disc.resize((104, 106), Image.Resampling.LANCZOS).save(path)
    images.members[member] = dict(file=member, source='panel.png#selector-disc',
                                  sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    return '../' + member


def _styles(item, lisu):
    family = 'pal4-lisu' if item and lisu else 'pal4-libian'
    size = 14 if item else 23
    rim = 1.72 if item else 1.82
    # Final 71-submenu replaced only normal/hover. Fit the gradient to
    # the sampled colour trough and lower plateau of the original lettering.
    return f"""
    .adaptive-battle-list .badge .content {{
        width:30dp; height:30dp; line-height:30dp; font-family:pal4-libian;
        font-size:30dp; color:#6a310e; font-effect:relative-outline(2.55 54 #fff6ba);
        text-align:center; white-space:pre; font-weight:normal;
    }}
    .battle-tab .content {{
        width:42dp; height:{size}dp; line-height:{size}dp; font-family:{family};
        font-size:{size}dp; font-weight:normal; white-space:pre; text-align:center;
        color:#001725; font-effect:relative-outline({rim} {size*1.8:g} #ffffff),
            {_GRADIENTS[0]};
    }}
    .battle-tab:hover .content, .battle-tab:focus .content {{
        margin-top:-1dp; color:#00b44d; font-effect:relative-outline({rim} {size*1.8:g} #ffffff),
            {_GRADIENTS[1]};
    }}
    .battle-tab.chosen .content, .battle-tab:active .content {{
        margin-top:-14.8dp; color:{'#823607' if item else '#8a3805'};
        font-effect:relative-outline(1.35 {size*1.8:g} #ffffdc);
    }}
    .battle-tab:disabled .content {{
        margin-top:0; color:#162631; font-effect:relative-outline(1.35 {size*1.8:g} #649493);
    }}
    """


def build_combat_selectors(output, ui, blanks, *, lisu=False):
    images = PageImages(ui, output)
    folder = blanks.resolve().parent.parent / '08 战斗'
    files = {p.stem.rsplit('_', 1)[-1]: p for d in ('战斗子菜单', '指令转盘') for p in (folder / d).glob('*.png')}
    libian = ImageFont.truetype(str(output / 'fonts/pal4-libian.ttf'), 400)
    item_font = ImageFont.truetype(str(output / 'fonts/pal4-lisu.ttf'), 400) if lisu else libian
    disc = _badge_plate(images, folder, files)
    # The HD archive repeats the same four blank circles for all eight tabs.
    plates = {i: combat_plate(images, files, 'zhangdouanniu-shui' + str(i)) for i in range(1, 5)}

    for kind in ('Magic', 'Property', 'Stunt'):
        layout = 'Combat' + kind + 'SelectWindow'
        path = output / 'layouts' / (layout + '.rml')
        document = ET.parse(path)
        canvas = document.find(".//*[@id='canvas']")
        canvas.set('class', 'viewport-canvas')
        root = canvas.find(".//*[@data-name='Root']")
        panel = root.find("./*[@data-name='WinSelect']")
        hd = ET.parse(ui / 'layouts' / (layout + '.xml'))
        windows = {w.get('Name'): w for w in hd.iter('Window')}
        nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
        rect = placement(windows['WinSelect'])
        # BattleMenuX scales the distance between the wheel and the list
        # centres, keeping the tab targets and row widths in design pixels.
        anchor = 'left:0%;margin-left:90dp;'
        if not rect.startswith(anchor) or 'width:313dp;' not in rect:
            raise ValueError(f'Unexpected combat selector panel: {layout}')
        root.set('class', root.get('class') + ' adaptive-battle-list')
        for element in (root, panel):
            element.set('data-layout-owned', 'left top width height')
        rect = rect.replace(anchor, 'left:30.8125%;margin-left:-156.5dp;')
        backdrop = nodes[{'Magic': 'WinSelect1', 'Property': 'WinSelect2', 'Stunt': 'WinSelect'}[kind]]
        skin(backdrop, windows[backdrop.get('data-name')], images)
        backdrop.set('data-layout-owned', (backdrop.get('data-layout-owned', '') + ' image').strip())
        badge = nodes['anniu-shu']
        badge.set('data-layout-owned', 'image text-style')
        badge.set('class', badge.get('class') + ' badge')
        label, cx = _BADGES[kind]
        badge.find('img').set('src', disc)
        combat_label(badge.find('span'), libian, label, cx, 52)
        item = kind == 'Property'
        align = []
        for name, label in _TABS.items():
            if name not in nodes:
                continue
            button = nodes[name]
            button.set('class', button.get('class') + ' battle-tab')
            button.set('data-layout-owned', 'image text-style')
            for img in button.findall('img'):
                img.set('src', plates[_STATES[img.get('class').split()[-1]]])
            tab = f'.battle-tab[data-name="{name}"]'
            if item:
                button.set('class', button.get('class') + ' battle-item-tab')
                button.find('span').text = label
                align.extend(_item_rules(tab, label, item_font))
                continue
            normal, hover = _CENTRES[label]
            combat_label(button.find('span'), libian, label, 38, normal, size=23, width=42)
            for states, y in ((('hover', 'focus'), hover), (('active',), 30), (('disabled',), 58)):
                selector = ','.join(f'{tab}:{state} .content' for state in states)
                if 'active' in states:
                    selector += f',{tab}.chosen .content'
                align.append(f'{selector} {{ margin-top:{(y-normal)/1.8:.4f}dp; }}')
        listing = nodes['List']
        listing.set('class', listing.get('class') + ' battle-list')
        bind_inventory_list(listing, windows['List'], images)
        if not item:
            for key in ('skillattack', 'skillcure', 'skillbuff'):
                listing.set('data-skin-' + key, images.sprite('set:gy0 image:' + key))
        ET.SubElement(document.find('head'), 'style').text = (
            '#canvas .adaptive-battle-list { left:0;top:50%;margin-top:-300dp;width:100%;height:600dp; }\n'
            '#canvas .adaptive-battle-list [data-name="WinSelect"] { ' + rect + ' }' +
            _styles(item, lisu) + '\n'.join(align))
        document.write(path, encoding='utf-8')
    return list(images.members.values())
