"""Validate source bitmap fonts and native StaticText/RmlUi rendering, hidden and bounded."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    executable = build/'Release/pal4_native_bitmap_font_oracle.exe'
    source = game_root/'gamedata/ui.cpk'
    before = digest(source)
    output.mkdir(parents=True)
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    metrics = json.loads((output/'native/metrics.json').read_text())
    rendering = json.loads((output/'native/rendering.json').read_text())
    assert metrics['status'] == rendering['status'] == 'passed'
    assert len(metrics['fonts']) == 7 and metrics['glyph_count'] == 109
    assert rendering['cases'] == 45 and rendering['channel_tolerance'] == 2
    assert not any(line.startswith(('0:', '1:', '2:', '3:'))
                   for line in (output/'native/rmlui.log').read_text().splitlines())
    raw_files = list((output/'native').glob('*.rgba'))
    assert len(raw_files) == 90
    for raw in raw_files:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    assert digest(source) == before
    receipt = dict(status='passed', scope='seven original bitmap fonts and Level_font StaticText fixture',
                   fonts=7, glyphs=109, static_text_render_cases=45, max_channel_tolerance=2,
                   original_ui_sha256=before, original_sources_unchanged=True,
                   executable_sha256=digest(executable), asset_directory=str(assets),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   actual_game_role_page=False, non_native_resolution_validated=False,
                   all_ui_migrated=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
