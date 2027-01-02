"""Only use lettering-free artwork. Never replace an authored caption or font."""
from collections import defaultdict
import json
from xml.etree import ElementTree

from deploy_runtime_assets import digest
from project_paths import RMLUI_ASSETS


def kit_key(reference):
    return reference.removeprefix('set:').replace(' image:', '|')


def blank_face(key):
    """New 2.0.7 blank faces for existing live states; not dynamic aliases."""
    if key == 'zhujiemian0|dikuang':
        return 'maimai0|aitherMinimapPlaque'
    for stem, dest, states in (
            ('biaoti20|shangyiye', 'biaoti0|galleryHD_', ('1','2','3','no')),
            ('biaoti20|xiayiye', 'biaoti0|galleryHD_', ('1','2','3','no')),
            ('maimai0|anniu', 'biaoti20|quizHD_', ('1','2','3')),
            ('maimai0|anniunew', 'biaoti20|quizHD_', ('1','2','3')),
            ('zhujiemian0|dituanniu', 'biaoti30|storyHD_', ('1','2','3'))):
        if key.startswith(stem) and key[len(stem):] in states:
            return dest+key.split('|')[1]
    return key


def reviewed_art(sprites):
    reviews = json.loads((RMLUI_ASSETS/'text_free_sprite_reviews.json').read_bytes())
    return {kit_key(row['source']) for row in reviews['entries']
            if sprites.get(row['source'], {}).get('pixel_sha256') == row['pixel_sha256']}


def bind_live_art(stage, manifest, writer, refs):
    """Use control ownership, not a global substitution for shared skins.

    Chinese strings in the kit are not a translation catalog. Bind by original
    control/state, so the same output can display different RML captions.
    """
    sprites = json.loads((stage/'sprite-map.json').read_bytes())
    controls = {(r['layout'], r['name']):r['states']
                for r in json.loads((stage/'source-map.json').read_bytes())}
    bindings = defaultdict(list)
    allowed = {'modern-button', 'battle-category', 'battle-substitution',
               'dialog-text-button', 'trade-text-button', 'page-step-button', 'option-text-button'}
    for layout in manifest['layouts']:
        path = stage/layout['rml']
        document = ElementTree.parse(path)
        updated = False
        for button in document.iter():
            if button.tag not in ('div', 'button'):
                continue
            name = button.get('data-name')
            classes = set(button.get('class', '').split())
            compass = layout['xml'] == 'minimap.xml' and name in ('zuoxia1', 'BtnMinimap')
            if compass:
                if document.find(".//span[@class='compass-north minimap-background-north']") is None:
                    continue
            elif not classes & allowed or not any((s.text or '').strip() for s in button.findall('span')
                                                   if 'content' in s.get('class', '').split()):
                continue
            states = controls.get((layout['xml'], name), {})
            for node in button.findall('img'):
                tokens = set(node.get('class', '').split())
                if 'sprite' not in tokens:
                    continue
                active = tokens & states.keys()
                if len(active) != 1:
                    continue
                state, = active
                # Our option buttons already draw a separate checkmark.
                # The kit's checked face contains another checkmark.
                separate_mark = state == 'selected' and 'option-text-button' in classes
                reference = states.get('pressed' if separate_mark else state, '')
                key = kit_key(reference)
                if key not in refs or reference not in sprites:
                    continue
                node.set('src', sprites[reference]['file'])
                bindings[key].append(layout['xml']+':'+name+':'+state)
                updated = True
        if updated:
            document.write(path, encoding='utf-8')
            layout['rml_sha256'] = digest(path)
        if layout['xml'] == 'MainWindow.xml':
            # Keep initial focus, all visible borders and button faces together.
            hover = controls['MainWindow.xml', 'BtnNewGame']['hover']
            for image in document.iter('img'):
                src = image.get('src', '')
                key = src.removeprefix('../')
                normal = not any(c.endswith(('hover', 'pressed', 'disabled'))
                                 for c in image.get('class', '').split())
                if normal or src == sprites[hover]['file'] or 'BtnNewGame-hover' in src:
                    writer.priority[key] = 'menu-start'
                else:
                    writer.priority.setdefault(key, 'menu-states')
    return bindings, reviewed_art(sprites)
