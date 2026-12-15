"""Verify native menu/About with all original records and a legacy layout report."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def run(build, game_root, assets, oracle, output):
    from PIL import Image
    build, game_root, assets, oracle, output = (Path(p).resolve() for p in (build, game_root, assets, oracle, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    legacy = json.loads(oracle.read_text(encoding='utf-8'))
    assert legacy['status'] == 'passed' and legacy['backend'] == 'cegui' and legacy['visited'] == 16
    subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                    str(Path(__file__).with_name('test_native_windows.ps1')),
                    '-BuildDirectory', str(build), '-GameRoot', str(game_root),
                    '-AssetDirectory', str(assets), '-OutputDirectory', str(output)],
                   check=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'acceptance.json').read_text(encoding='utf-8-sig'))
    native = json.loads((output/'native/about-models.json').read_text(encoding='utf-8'))
    assert native['visited'] == 16
    for actual, expected in zip(native['records'], legacy['records'], strict=True):
        assert actual['id'] == expected['id'] and actual['lines'] == expected['lines'], actual['id']
        for field in ('width', 'height', 'content_height'):
            assert abs(actual[field]-expected[field]) < 0.02, (actual['id'], field, actual[field], expected[field])
    for raw in (output/'native').glob('*.rgba'):
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    receipt.update(legacy_text_and_geometry_match=True, legacy_report=str(oracle),
                   legacy_report_sha256=hashlib.sha256(oracle.read_bytes()).hexdigest(),
                   original_visual_parity=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'oracle', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.oracle, args.output)
