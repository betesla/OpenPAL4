"""Equipment page anchors and local artwork from the adaptive 0.1.3 layout."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin, source_image
from adaptive_pages import PageImages, placement


def bind_character_caption(node, rules):
    """Draw the character's live name over the shared header between the arrows."""
    for image in node.findall('img'):
        node.remove(image)
    if node.find("span[@class='content']") is None:
        ET.SubElement(node, 'span', {'class': 'content'})
    node.set('data-layout-owned', 'image text-style')
    node.set('class', node.get('class') + ' hd-character-name')
    # Center the visible LiBian strokes within the 27dp jade header. At
    # 1600x900 the reference has a 2px outline around 30px type.
    rules.append('.hd-character-name .content { font-family:pal4-libian; font-weight:500; font-size:20dp; '
                 'top:2.5dp; line-height:18dp; white-space:pre; text-align:center; color:#453f7f; '
                 'font-effect:relative-outline(2 30 #ffffff), vertical-gradient(#554f8e #2e2e66 #635da1 0.24 1); }')


def build_equipment(output, ui, blanks=None):
    from adaptive_property import bind_category, bind_sidebar, bind_inventory_list, prepare_new_badges, save_unprinted
    from adaptive_party import add_level_digits, clear_seal, LEVEL_STYLE

    path = output / 'layouts/EquipmentWindow.rml'
    document = ET.parse(path)
    head = document.find('head')
    ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    layout = ET.parse(ui / 'layouts/EquipmentWindow.xml')
    windows = {w.get('Name'): w for w in layout.iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-equipment')
    root.set('data-layout-owned', 'left top width height')

    # TallGameplay uses E=(H-600)/2. The stats row moves down by
    # 2E-min(36,0.18E) from the top of the viewport. Its parent thus ends at
    # H-77-min(36,0.18E), leaving all six slot hit regions inside this group.
    rules = ['''
#canvas .adaptive-equipment {
    left:0; top:0; width:100%; height:auto; bottom:9%; margin-bottom:23dp;
}
@media (max-aspect-ratio: 4/5) {
    #canvas .adaptive-equipment { bottom:113dp; margin-bottom:0; }
}
.adaptive-equipment .equipment-slot .content { line-height:24dp; white-space:pre; text-align:center; }
.adaptive-equipment .hd-category:active .selected { display:none; }
.adaptive-equipment .hd-category:active .pressed { display:block; }
''']
    prepare_new_badges(images, rules)
    flourish = windows['AitherLeftFlourish']
    root.insert(0, ET.Element('img', src=images.sprite(source_image(flourish)),
                              style='position:absolute;pointer-events:none;' + placement(flourish)))
    # Apply the runtime overrides only to group parents. All the list, arrow,
    # portrait and equipment children continue to use their local dp boxes.
    geometry = {
        'PanelList': 'left:50%;margin-left:-62dp;top:0;width:379dp;height:199dp;',
        'PanelDesc': 'left:50%;margin-left:-31dp;top:180dp;width:321dp;height:103dp;',
        'PanelProp': 'left:50%;margin-left:-31dp;top:282dp;width:321dp;height:103dp;',
        # kuang7 is one continuous strip. The stats and all six slots must
        # stay in the same coordinate system when the tall layout expands.
        'ImageRoleDataPanel': 'left:0;top:auto;bottom:1dp;width:706dp;height:137dp;',
        'touxiang': 'left:12dp;top:auto;bottom:-3dp;width:169dp;height:185dp;',
    }
    for name, node in nodes.items():
        if node is root:
            continue
        window = windows[name]
        node.set('style', geometry[name] if name in geometry else placement(window))
        if name == 'StaticRoleName':
            bind_character_caption(node, rules)
        elif name == 'PropertyClassImage':
            bind_sidebar(node, images, blanks, document)
        elif name == 'StaticLevel':
            # Share the party's vertical Chinese level display. Preserve
            # the red seal under the digits when the character changes.
            ref = window.find("Property[@Name='BackgroundImage']").get('Value')
            node[:] = []
            node.set('class', node.get('class') + ' role-level')
            _, _, seal = images.crop(ref)
            if seal.size != (65, 274):
                raise ValueError('Unexpected equipment level seal dimensions')
            clear_seal(seal, (10, 168, 61, 222))
            ET.SubElement(node, 'img', {'class': 'sprite normal', 'src': save_unprinted(images, ref, seal)})
            ET.SubElement(node, 'span', {'class': 'level-unit'}).text = '级'
            digits = ET.SubElement(node, 'div', {'class': 'level-column'})
            add_level_digits(digits)
            rules.append(LEVEL_STYLE)
            rules.append('''
.adaptive-equipment .level-column { position:absolute; left:1.5dp; top:4dp; width:15dp; pointer-events:none; }
.adaptive-equipment .level-unit { left:0; top:47dp; }
''')
        elif name == 'List':
            bind_inventory_list(node, window, images)
            node.set('data-skin-equipped', images.sprite('set:gy0 image:equiped'))
        else:
            if name == 'ImageRoleDataPanel':
                # kuang7 includes the complete border (FrameEnabled=False).
                for overlay in node.findall("*[@class='frame']"):
                    node.remove(overlay)
            skin(node, window, images)
            if name.startswith('ImageRoleEquip'):
                node.set('class', node.get('class') + ' equipment-slot')
            if name.startswith('BtnEquipmentClass'):
                bind_category(node, window, images, ui)
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
