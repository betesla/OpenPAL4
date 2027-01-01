"""Style the native OpenPAL4 settings dialog with the shared HD skin."""
import xml.etree.ElementTree as ET


def build_player_settings(output, *, lisu):
    path = output / 'layouts/PlayerSettings.rml'
    document = ET.parse(path)
    canvas = document.find(".//*[@id='canvas']")
    canvas.set('class', 'viewport-canvas settings-screen')
    panel = canvas.find(".//*[@id='player-settings']")
    panel.set('class', 'hd-settings')
    heading = panel.find(".//*[@class='settings-heading']")
    heading.text = '游戏设置'
    # Reuse exactly the plates already prepared for save/load, the inn and
    # trade. Keeping logical image paths lets the atlas instancer select UVs.
    def art(parent, stem, cls, style=''):
        member = f'skins/hd-{stem}.tga'
        if not (output / member).is_file():
            raise ValueError(f'Player settings skin missing: {member}')
        return ET.SubElement(parent, 'img', {'src': '../' + member, 'class': cls, 'style': style})

    frame = ET.Element('div', {'class': 'settings-frame'})
    panel.insert(0, frame)
    base = 'biaoti20-loadHD_'
    art(frame, base + 'kuang11', 'settings-cap')
    body = ET.SubElement(frame, 'div', {'class': 'settings-paper'})
    # Cover the semi-transparent top edge of each repeat with the solid
    # bottom edge of the preceding tile, including at fractional UI scales.
    for top in reversed(range(0, 444, 103)):
        art(body, base + 'kuang12', 'paper-tile', f'top:{top}dp;')
    art(frame, base + 'kuang13', 'settings-base')
    art(frame, base + 'huawen2', 'settings-trim')

    for button in panel.iter('button'):
        text = button.text
        button.text = None
        action = not button.get('data-name').startswith('Tab')
        for i, state in enumerate(('normal', 'hover', 'pressed'), 1):
            art(button, f'duihuakuang0-wentikuanganniu{i}', state)
        ET.SubElement(button, 'span', {'class': 'settings-caption'}).text = text
        if action:
            button.set('class', (button.get('class', '') + ' settings-action').strip())

    # The platform supplies the rows at run time. The view copies this
    # markup into arrow buttons and can still open older text-only packs.
    for direction, suffix in [('left', 'zuo'), ('right', 'you')]:
        template = ET.SubElement(canvas, 'div', {'id': 'settings-' + direction, 'style': 'display:none;'})
        for i, state in [(3, 'normal'), (1, 'hover'), (2, 'pressed')]:
            art(template, f'gy0-sanjiao{suffix}{i}', state)
    head = document.find('head')
    head.find("link[@href='../player_settings.rcss']").set('href', '../player_settings_hd.rcss')
    if not lisu:
        ET.SubElement(head, 'style').text = '#player-settings.hd-settings button { font-family:pal4-libian; }'
    document.write(path, encoding='utf-8')
