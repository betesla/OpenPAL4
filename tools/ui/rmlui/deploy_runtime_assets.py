"""Install converted player UI resources into a private game's ui/rmlui directory.

Dynamic font faces remain in the user's original UI package. This tool installs
the current generated layout/sprite/sequence/metrics payload; it does not export
original assets, distribute them, or claim that all UI/platforms are migrated.
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import tempfile
from layout_integrity import verify_layout_integrity


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def runtime_members(assets):
    manifest = json.loads((assets/'manifest.json').read_text(encoding='utf-8'))
    if manifest['format'] != 1 or manifest['design_size'] != [800, 600] or not manifest['layouts']:
        raise ValueError('Unsupported converted UI manifest')
    verify_layout_integrity(assets, manifest)
    members = {'manifest.json', 'pal4.rcss', 'catalog.txt', 'sprites.txt',
               'sequences.txt', 'font-metrics.txt', 'source-map.json', 'sprite-map.json'}

    def add(member, prefix, suffix):
        path = PurePosixPath(member)
        if (not member.startswith(prefix) or not member.endswith(suffix) or
                path.is_absolute() or '..' in path.parts or '\\' in member or ':' in member):
            raise ValueError(f'Invalid converted UI member: {member}')
        members.add(member)

    for stylesheet in manifest.get('stylesheets',[]):
        add(stylesheet,'','.rcss')
    for template in manifest.get('templates',[]):
        add(template['file'],'templates/','.rml')
        if digest(assets/template['file'])!=template['sha256']:
            raise ValueError('Native RmlUi template hash mismatch')
    if 'custom_fonts' in manifest:
        members.add('custom-fonts.txt')
    for font in manifest.get('custom_fonts',[]):
        add(font['file'],'fonts/','.ttf')
        if digest(assets/font['file'])!=font['sha256']:raise ValueError('Custom font hash mismatch')
    for image in manifest.get('project_images',[]):
        prefix=next((part for part in ('buttons/','skins/','toolbar/') if image['file'].startswith(part)),None)
        if prefix is None:raise ValueError('Invalid project image directory')
        add(image['file'],prefix,'.tga')
        if digest(assets/image['file'])!=image['sha256']:raise ValueError('Project image hash mismatch')

    for layout in manifest['layouts']:
        add(layout['rml'], 'layouts/', '.rml')
    for sequence in manifest['sequences']:
        add(sequence['file'], 'sequences/', '.seqimage')
    sprites = json.loads((assets/'sprite-map.json').read_text(encoding='utf-8'))
    for sprite in sprites.values():
        add(sprite['file'].removeprefix('../'), 'sprites/', '.tga')
    for font in manifest['fonts']:
        if 'metrics_file' in font:
            add(font['metrics_file'], 'fonts/', '.metrics.xml')
            if digest(assets/font['metrics_file']) != font['metrics_sha256']:
                raise ValueError('Source font metrics hash mismatch')
    # Session consumes these catalogs directly. A stale index must not publish
    # successfully merely because the files named by the manifest still exist.
    expected_catalogs = {
        'catalog.txt': {row['xml']: row['rml'] for row in manifest['layouts']},
        'sprites.txt': {key: row['file'].removeprefix('../') for key, row in sprites.items()},
        'sequences.txt': {row['name']: row['file'] for row in manifest['sequences']},
        'font-metrics.txt': {row['name']+':'+str(int(row['size'])): row['metrics_file']
                             for row in manifest['fonts'] if 'metrics_file' in row},
    }
    if 'custom_fonts' in manifest:
        expected_catalogs['custom-fonts.txt']={row['file']:row['family'] for row in manifest['custom_fonts']}
    for name, expected in expected_catalogs.items():
        pairs = [line.split('\t') for line in (assets/name).read_text(encoding='utf-8').splitlines()]
        if any(len(pair) != 2 or not all(pair) for pair in pairs):
            raise ValueError(f'Invalid converted UI catalog: {name}')
        if len(dict(pairs)) != len(pairs) or dict(pairs) != expected:
            raise ValueError(f'Converted UI catalog does not match metadata: {name}')
    for member in members:
        source = assets/member
        if not source.is_file() or not source.resolve().is_relative_to(assets):
            raise ValueError(f'Missing or foreign converted UI member: {member}')
    return sorted(members)


def deploy(assets, destination, *, atlas_size=None):
    assets, destination = Path(assets).resolve(), Path(destination).resolve()
    if destination.exists():
        raise FileExistsError(f'UI deployment already exists: {destination}')
    if destination.is_relative_to(assets) or assets.is_relative_to(destination):
        raise ValueError('Converted source and installed UI must be separate directories')
    members = runtime_members(assets)
    # Validate the complete payload before publishing a directory. No partial UI
    # may look installed after a missing source file or interrupted copy.
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.rmlui-stage-', dir=destination.parent) as temporary:
        payload = Path(temporary)/'payload'
        payload.mkdir()
        hashes = {}
        packed, generated = set(), set()
        if atlas_size is not None:
            if not 256 <= atlas_size <= 4096:
                raise ValueError('UI atlas size must be between 256 and 4096')
            from runtime_atlases import build_atlases
            packed, generated = build_atlases(assets, payload, members, atlas_size)
            hashes.update((member, digest(payload/member)) for member in sorted(generated))
        for member in members:
            if member in packed:
                continue
            target = payload/member
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(assets/member, target)
            hashes[member] = digest(target)
            if hashes[member] != digest(assets/member):
                raise RuntimeError(f'UI resource changed while copying: {member}')
        receipt = dict(format=1, source_manifest_sha256=hashes['manifest.json'],
                       dynamic_fonts='original-ui-package', generated_assets_required=True,
                       all_ui_migrated=False, members=hashes)
        if packed:
            receipt.update(atlas_format=1, packed_images=len(packed), atlas_pages=len(generated)-1)
            if set(hashes) != (set(members) - packed) | generated or runtime_members(assets) != members:
                raise RuntimeError('UI atlas membership changed while copying')
        elif runtime_members(payload) != members:
            raise RuntimeError('UI deployment metadata changed while copying')
        (payload/'deployment.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
        if destination.exists():
            raise FileExistsError(f'UI deployment appeared while staging: {destination}')
        payload.rename(destination)
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--pack-atlases', nargs='?', const=4096, type=int, metavar='MAX_SIZE',
                        help='Combine generated TGA images into shared sheets (maximum side defaults to 4096)')
    parser.add_argument('--game-root', type=Path, required=True,
                        help='Private reconstructed game install; original game files are not modified')
    args = parser.parse_args()
    if not args.game_root.is_dir():
        parser.error('Game install directory must already exist')
    receipt = deploy(args.assets, args.game_root/'ui/rmlui', atlas_size=args.pack_atlases)
    print(json.dumps(dict(destination=str(args.game_root/'ui/rmlui'),
                          files=len(receipt['members']),
                          source_manifest_sha256=receipt['source_manifest_sha256'])))


if __name__ == '__main__':
    main()
