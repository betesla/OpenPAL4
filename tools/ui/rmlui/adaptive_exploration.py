"""HD artwork for the two exploration actions beside the minimap."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin
from adaptive_minimap import minimap_placement
from adaptive_pages import PageImages
from adaptive_portrait import bind_hud_sprites


def build_exploration(output, ui, source):
    """Decorate the skill document without changing its shared minimap tree."""
    path = output / 'layouts/minimap.rml'
    document = ET.parse(path)
    nodes = {e.get('data-name'): e for e in document.iter() if e.get('data-name')}
    windows = {w.get('Name'): w for w in ET.parse(ui / 'layouts/minimap.xml').iter('Window')}
    images = PageImages(ui, output)
    for name in ('dituanniudi1', 'BtnSkill', 'BtnMarker'):
        node, window = nodes[name], windows[name]
        node.set('style', minimap_placement(window))
        skin(node, window, images)

    # The game resolves the appropriate icon by leader and can replace all
    # four states even when the role has no interactive exploration skill.
    names = [f'dituanniuxiangzi{index}{state}' for index in range(1, 5)
             for state in ('', '_2')]
    bind_hud_sprites(nodes['BtnSkill'], images, source, names)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
