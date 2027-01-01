"""Pack the verified TGA payload without changing layout or sprite identities."""
from collections import defaultdict
import xml.etree.ElementTree as ET

from PIL import Image
from atlas_packing import pack_images


# A title-only session should not upload gameplay portraits, gallery frames
# or a full inventory. The fallback sprite catalog also serves animations.
_FAMILIES = {
    'MainWindow': 'title',
    'sysToolBar': 'menu', 'frameToolbar': 'menu', 'decorator': 'menu',
    'gameInfo': 'menu', 'RoleStateWindow': 'menu',
    'loadWindow': 'storage', 'savewindow': 'storage', 'SystemSetting': 'storage',
    'TradeSelectWindow': 'trade', 'TradeWindow': 'trade',
    'jigsawWindow': 'puzzle', 'puzzleWindow': 'puzzle',
    'PropertyWindow': 'inventory', 'EquipmentWindow': 'inventory',
    'magicWindow': 'inventory', 'SmithWindow': 'inventory', 'MissionWindow': 'inventory',
    'moviePreviewWindow': 'gallery', 'MoviePlayWindow': 'gallery',
    'picturePreviewWindow': 'gallery', 'PictureViewWindow': 'gallery',
}


def group_images(assets, members):
    families = defaultdict(set)
    loose = set()
    for member in members:
        if not member.endswith('.rml'):
            continue
        family = _FAMILIES.get((assets / member).stem, 'shared')
        for node in ET.parse(assets / member).iter():
            for attr, value in node.attrib.items():
                if not value.startswith('../') or not value.endswith('.tga'):
                    continue
                path = value[3:]
                # CPU transitions need individual pixel buffers. Also leave
                # explicitly cropped images in their own coordinate system.
                if node.tag == 'pal4-state-image' or (attr == 'src' and
                        (node.tag != 'img' or 'rect' in node.attrib or 'sprite' in node.attrib)):
                    loose.add(path)
                # Quest illustrations are only needed on the active task tab.
                families[path].add('quest' if attr.startswith('data-quest-') else family)
    groups = defaultdict(list)
    for path in members:
        if path.endswith('.tga') and path not in loose:
            uses = {'puzzle'} if path.startswith('skins/puzzle-') else families[path]
            if path.startswith('skins/result-zi0-'):
                uses = {'result'}
            group = next(iter(uses)) if len(uses) == 1 else 'shared'
            groups['stock' if path.startswith('sprites/') else group].append(path)
    return groups


def build_atlases(assets, payload, members, max_size):
    groups = group_images(assets, members)
    regions = pack_images(assets, payload / 'skins', groups, max_size)
    if not regions:
        raise ValueError('No eligible UI images to pack')
    pages = defaultdict(list)
    lines = []
    for name, (page, x, y, w, h) in sorted(regions.items()):
        packed = 'skins/' + page
        pages[packed].append((name, x, y, w, h))
        lines.append(f'{name}\t{packed}\t{x} {y} {w} {h}\n')
    # Verify the actual serialized page, including RGB under transparent pixels.
    for page, crops in pages.items():
        with Image.open(payload / page) as atlas:
            for name, x, y, w, h in crops:
                with Image.open(assets / name) as image:
                    crop = atlas.crop((x, y, x+w, y+h))
                    if image.size != (w, h) or crop.tobytes() != image.convert('RGBA').tobytes():
                        raise ValueError(f'Atlas region differs from source: {name}')
    (payload / 'atlases.txt').write_text(''.join(lines), encoding='utf-8', newline='\n')
    return set(regions), set(pages) | {'atlases.txt'}
