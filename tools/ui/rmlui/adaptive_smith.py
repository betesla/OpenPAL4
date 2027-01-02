"""Native forge layout and artwork from the multi-aspect 0.1.3 release."""
import xml.etree.ElementTree as ET

from adaptive_menu import skin, source_image
from adaptive_pages import PageImages, placement
from adaptive_property import bind_category, bind_inventory_list, bind_sidebar


def build_smith(output, ui, blanks=None):
    path = output / 'layouts/SmithWindow.rml'
    document = ET.parse(path)
    head = document.find('head')
    ET.SubElement(head, 'link', type='text/rcss', href='../sequence_layers.rcss')
    canvas = document.find(".//div[@id='canvas']")
    canvas.set('class', 'viewport-canvas')
    nodes = {e.get('data-name'): e for e in canvas.iter() if e.get('data-name')}
    windows = {w.get('Name'): w for w in ET.parse(ui / 'layouts/SmithWindow.xml').iter('Window')}
    images = PageImages(ui, output)
    root = nodes['Root']
    root.set('class', root.get('class') + ' adaptive-smith')
    root.set('data-layout-owned', 'left top width height')
    flourish = windows['AitherLeftFlourish']
    root.insert(0, ET.Element('img', src=images.sprite(source_image(flourish)),
                              style='position:absolute;pointer-events:none;' + placement(flourish)))

    # adaptive_pages::Apply moves each complete stack, with 330dp between
    # origins and a 31dp inset for both detail frames. TallGameplay keeps
    # these groups at the top while the shop footer follows the viewport.
    panels = {
        'WindowEquipment': 8, 'WindowEquipmentInfo': 39, 'WindowEquipmentAttr': 39,
        'WindowPrescription': 338, 'WindowPrescriptionInfo': 369, 'WindowPrescriptionAttr': 369,
    }
    rules = ['''
#canvas .adaptive-smith { left:0; top:0; width:100%; height:523dp; overflow:visible; }
.adaptive-smith .hd-category:active .selected { display:none; }
.adaptive-smith .hd-category:active .pressed { display:block; }
''']
    for name, node in nodes.items():
        if node is root:
            continue
        window = windows[name]
        rect = placement(window)
        if name in panels:
            rect += f'left:50%;margin-left:{panels[name]-400}dp;'
        elif name == 'StaticImageSystemBar':
            rect = 'left:0;right:68dp;width:auto;top:100vh;margin-top:-18dp;height:18dp;'
        node.set('style', rect)
        if name in ('ListEquipment', 'ListPrescription'):
            # The scroller rebuilds its rows under the live header variants.
            bind_inventory_list(node, window, images)
            node.set('data-skin-equipped', images.sprite('set:gy0 image:equiped'))
        elif name == 'zuozi':
            bind_sidebar(node, images, blanks, document)
        elif node.find('img') is not None:
            # Keep the original content spans for the dynamic action text.
            skin(node, window, images)
            if name in ('ButtonLeft', 'ButtonRight'):
                # The shared menu skin skips OiramLook, but the two disabled
                # arrows here reference its 4x button plate.
                disabled = window.find("Property[@Name='olDisabledImage']")
                node.find("img[@class='sprite disabled']").set('src', images.sprite(disabled.get('Value')))
            if window.find("Property[@Name='HoverSegImage']") is not None:
                node.set('data-layout-owned', 'image')
                bind_category(node, window, images, ui)
    ET.SubElement(head, 'style').text = '\n'.join(rules)
    document.write(path, encoding='utf-8')
    return list(images.members.values())
