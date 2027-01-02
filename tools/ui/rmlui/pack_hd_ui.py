"""Build a private, atlas-only RmlUi deployment from a local 2.0.7 art kit."""
import argparse
from collections import defaultdict
import csv
from io import BytesIO, StringIO
import json
from pathlib import Path
import re
import shutil
import tempfile
from xml.etree import ElementTree
from zipfile import ZipFile

from PIL import Image

from atlas_pages import AtlasWriter
from hd_frames import bind_frames
from hd_live_art import bind_live_art, blank_face, kit_key
from deploy_runtime_assets import digest, runtime_members


def load_json(path):
    return json.loads(path.read_bytes())


def write_json(path, value):
    path.write_bytes(json.dumps(value, indent=2, ensure_ascii=False).encode('utf-8'))


def rgba(stream):
    with Image.open(stream) as image:
        if max(image.size) > 4096:
            raise ValueError('UI texture exceeds 4096')
        return image.convert('RGBA')


def original_regions(original):
    """Match by CEGUI set AND image. Different sets can share a PNG."""
    result = {}
    for path in sorted((original/'imagesets').glob('*.imageset')):
        root = ElementTree.parse(path).getroot()
        member = root.attrib['Imagefile'].replace('\\', '/').removeprefix('gamedata/ui/')
        for entry in root.findall('Image'):
            key = root.attrib['Name']+'|'+entry.attrib['Name']
            box = tuple(int(entry.attrib[field]) for field in ('XPos', 'YPos', 'Width', 'Height'))
            if key in result or min(box) < 0 or min(box[2:]) == 0:
                raise ValueError('invalid original region: '+key)
            result[key] = (member, box)
    return result


def original_uri(region):
    member, box = region
    return 'pal4-ui:'+member+'?'+','.join(map(str, box))+',0'


def kit_data(archive):
    # No extraction and no execution of the scripts or layouts in the kit.
    names = archive.namelist()
    roots = [s.removesuffix('位置与译文.json') for s in names if s.endswith('/位置与译文.json')]
    if len(roots) != 1 or len(names) != len(set(names)):
        raise ValueError('ambiguous art kit')
    root, = roots
    strings = json.loads(archive.read(root+'位置与译文.json'))
    if not strings or any(not re.fullmatch('[0-9]{4}', r['id']) for r in strings):
        raise ValueError('expected four-digit kit IDs')
    refs = {r['key']: r for r in strings}
    if len(refs) != len(strings) or len({r['id'] for r in strings}) != len(strings):
        raise ValueError('duplicate translated sprite')
    data = archive.read(root+'08 无字图集/切片清单.csv').decode('utf-8-sig')
    rows = {}
    for row in csv.DictReader(StringIO(data)):
        key = row['资源键']
        if key in rows:
            raise ValueError('duplicate HD key: '+key)
        box = tuple(int(row[f]) for f in ('X', 'Y', '宽', '高'))
        atlas = row['图集文件']
        if key in refs:
            r = refs[key]
            if (r['atlas'] != atlas or tuple(r['box']) != box or r['id'] != row['部件编号']
                    or not r['file'].startswith('01 高清部件/') or '..' in r['file'].split('/')):
                raise ValueError('inconsistent kit metadata: '+key)
        rows[key] = (atlas, box, row['名称'] == '透明占位')
    if refs.keys()-rows.keys():
        raise ValueError('kit is missing referenced slices')
    return root, refs, rows


def compile_sprites(writer, assets, original, archive, kit, live, reviewed):
    root, refs, rows = kit
    sprites = {kit_key(key): row for key, row in load_json(assets/'sprite-map.json').items()}
    regions = original_regions(original)
    for key, sprite in sprites.items():
        if regions.get(key) != (sprite['atlas'], tuple(sprite['region'])):
            raise ValueError('wrong original export for '+key)

    # A dynamic URI has no set/name. Never silently choose between different
    # keys using the same original rectangle; static references remain unique.
    owners = defaultdict(list)
    for key, region in regions.items():
        owners[region].append(key)
    fallback, groups = {}, defaultdict(list)
    faces = {key:blank_face(key) for key in live}
    for key, (member, (_, _, w, h)) in regions.items():
        art = faces.get(key, key)
        if art not in rows or rows[art][2]:
            fallback[key] = 'placeholder' if key in rows else 'no HD key'
            continue
        if key not in live and (key in refs or key not in reviewed):
            fallback[key] = 'preserve project binding'
            continue
        atlas, (_, _, width, height), _ = rows[art]
        # A wide-screen replacement with a different shape requires a layout
        # change, not an unconditional stretch. Allow rounding on thin borders.
        if abs(width*h-height*w) > max(w, h, 0.10*height*w):
            fallback[key] = 'changed aspect ratio'
            continue
        groups[atlas].append(key)

    used, ambiguous = set(), []
    for atlas, keys in sorted(groups.items()):
        sheet = rgba(BytesIO(archive.read(root+'08 无字图集/ui/'+atlas)))
        entries = []
        for key in keys:
            art = faces.get(key, key)
            x, y, w, h = rows[art][1]
            if min(x, y) < 0 or min(w, h) <= 0 or x+w > sheet.width or y+h > sheet.height:
                raise ValueError('invalid HD crop: '+key)
            if key in live:
                # Only the lettering-free artwork is a runtime input.
                image = rgba(BytesIO(archive.read(root+refs[art]['file'])))
                if image.size != (w, h):
                    raise ValueError('wrong blank image size: '+key)
            else:
                image = sheet.crop((x, y, x+w, y+h))
            if not image.getbbox():
                fallback[key] = 'empty HD image'
                continue
            bindings = []
            if key in sprites:
                bindings.append((sprites[key]['file'].removeprefix('../'), sprites[key]['size']))
            region = regions[key]
            if key not in live and len(owners[region]) == 1:
                bindings.append((original_uri(region), region[1][2:]))
            elif key not in live:
                ambiguous.append(key)
            if bindings:
                entries.append((image, bindings))
                used.add(key)
        writer.group(atlas, entries)

    if live.keys()-used:
        raise ValueError(f'cannot bind empty or incompatible art: {sorted(live.keys()-used)}')
    retained = {k: fallback[k] for k in sorted(sprites.keys() & fallback.keys())}
    writer.group('retained', [(rgba(assets/sprites[k]['file'].removeprefix('../')),
                              [(sprites[k]['file'].removeprefix('../'), sprites[k]['size'])]) for k in retained])
    return dict(hd_keys=len(used), static_hd=len(sprites)-len(retained), retained=retained,
                ambiguous_dynamic=sorted(ambiguous), reviewed_art=sorted(used-live.keys()),
                live_bindings={faces[k]:live[k] for k in sorted(live)}, live_faces=len(live),
                live_sources={v:k for k,v in faces.items() if k!=v},
                live_controls=len({b.rsplit(':', 1)[0] for v in live.values() for b in v}),
                unbound_labels=sorted(refs.keys()-set(faces.values())))


def project_group(name):
    if name.startswith('toolbar/'):
        return name.split('-frame-')[0]
    if name.startswith(('buttons/', 'skins/main-menu-', 'skins/menu-foreground-')):
        return 'menu'
    if name.startswith(('skins/command-', 'skins/battle-', 'skins/ending-')):
        return 'combat'
    return 'project'


def pack(assets, original, kit, output):
    assets, output = assets.resolve(), output.resolve()
    if output.exists():
        raise FileExistsError(output)
    members = runtime_members(assets)
    manifest = load_json(assets/'manifest.json')
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.atlas-', dir=output.parent) as tmp:
        stage = Path(tmp)/'ui'
        stage.mkdir()
        writer = AtlasWriter(stage)
        project = defaultdict(list)
        for name in members:
            if name.endswith('.tga'):
                if not name.startswith('sprites/'):
                    # CPU-blended toolbar frames: one load per icon, not per frame.
                    project[project_group(name)].append(name)
                continue
            (stage/name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(assets/name, stage/name)
        with ZipFile(kit) as archive:
            data = kit_data(archive)
            frames = bind_frames(stage, manifest, writer, archive, data)
            live, reviewed = bind_live_art(stage, manifest, writer, data[1])
            report = compile_sprites(writer, assets, original, archive, data, live, reviewed)
            report.update(frame_bindings=frames, frame_keys=len(frames),
                          frame_pages=len({v.split(':')[0] for values in frames.values() for v in values}),
                          unbound_labels=sorted(data[1].keys()-report['live_bindings'].keys()-frames.keys()))
            report['hd_keys'] += len(frames.keys()-live.keys()-set(report['reviewed_art']))
        for group, names in sorted(project.items()):
            entries = []
            for name in names:
                image = rgba(assets/name)
                entries.append((image, [(name, image.size)]))
            writer.group(group, entries)
        pages = writer.finish()
        report['dynamic'] = sum(k.startswith('pal4-ui:') for k in writer.index)
        physical = {name for name in members if name.endswith('.tga')}
        physical.update(item['file'] for item in manifest['project_images'])
        if physical != {name for name in writer.index if not name.startswith('pal4-ui:')}:
            raise ValueError('atlas does not cover the generated textures')
        manifest['texture_atlas'] = dict(version=1, index='sprites/atlas.txt', pages=pages,
                                         kit_sha256=digest(kit), **report)
        write_json(stage/'manifest.json', manifest)
        hashes = {p.relative_to(stage).as_posix(): digest(p) for p in sorted(stage.rglob('*')) if p.is_file()}
        write_json(stage/'deployment.json', dict(format=1, source_manifest_sha256=hashes['manifest.json'],
                   dynamic_fonts='original-ui-package', generated_assets_required=True,
                   all_ui_migrated=False, members=hashes))
        stage.rename(output)
    return dict(textures=len(physical), pages=len(pages), **{k:v for k,v in report.items() if isinstance(v, int)})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets', type=Path, required=True, help='converted or deployed loose RmlUi assets')
    parser.add_argument('--original', type=Path, required=True, help='matching original ui.cpk export')
    parser.add_argument('--kit', type=Path, required=True, help='2.0.7 production ZIP')
    parser.add_argument('--output', type=Path, required=True, help='new runtime UI directory')
    print(json.dumps(pack(**vars(parser.parse_args()))))
