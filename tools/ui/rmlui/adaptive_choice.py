"""HD SelectDialog frame and button states for variable-length story choices."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin
from adaptive_pages import PageImages, placement


def build_choice(output, ui, source):
    path = output / 'layouts/SelectDialog.rml'
    document = ET.parse(path)
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    images = PageImages(ui, output)

    def windows(folder):
        return {w.get('Name'): w for w in ET.parse(folder / 'layouts/SelectDialog.xml').iter('Window')}

    hd, original = windows(ui), windows(source)
    # The HD release keeps the original question, panel and button metrics.
    # Keep their literal dp offsets (including the cloned answer's 39dp inset).
    for name in ('Panelhead', 'EditQuestion', 'Panelbody', 'StaticAnswer', 'Panelfoot'):
        if placement(hd[name]) != placement(original[name]):
            raise ValueError(f'Unexpected SelectDialog template geometry: {name}')
        if name != 'EditQuestion':
            skin(nodes[name], hd[name], images)

    # Center the visible 278dp frame, not the 800dp parent. The original
    # 35% left anchor put its midpoint 19dp to the right of the scene label.
    # Keep the 30% vertical anchor as the list grows downwards.
    root = nodes['di']
    root.set('class', root.get('class') + ' story-choice')
    root.set('data-layout-owned', 'left top')
    ET.SubElement(document.find('head'), 'style').text = (
        '.widget.story-choice { left:50%; top:50%; margin-left:-139dp; margin-top:-120dp; }')
    document.write(path, encoding='utf-8')
    return list(images.members.values())
