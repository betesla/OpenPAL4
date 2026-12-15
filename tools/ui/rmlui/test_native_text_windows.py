"""Verify hidden native tutorial/hint services and original tutorial layout."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from native_capture import parse_size, read_rgba


def run(build, game_root, assets, oracle, output, size=(800, 600)):
    from PIL import Image
    build, game_root, assets, oracle, output = (Path(p).resolve() for p in (build, game_root, assets, oracle, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    output.mkdir(parents=True)
    executable = build/'Release/pal4_native_rmlui_text_window_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native'), *map(str, size)],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['native_sdk_wait'] and receipt['native_hint_timer']
    assert receipt['native_seen_gate'] and receipt['original_input'] and not receipt['cegui_text_windows_created']
    assert receipt['rich_text_pixels'] > 10
    help_catalog = json.loads((output/'native/help-catalog-receipt.json').read_text())
    help_rows = json.loads((output/'native/help-catalog.json').read_text())
    assert help_catalog['status'] == 'passed' and help_catalog['real_controller']
    assert help_catalog['source_records'] == help_catalog['private_seen_saves'] == len(help_rows) == 85
    assert len({row['record'] for row in help_rows}) == 85
    assert help_catalog['activity_keys'] and help_catalog['documents_retired']
    actual = json.loads((output/'native/tutorial-layout.json').read_text(encoding='utf-8'))
    legacy = json.loads(oracle.read_text(encoding='utf-8'))
    assert actual['lines'] == legacy['lines'] and len(actual['lines']) == 17
    for field in ('width', 'height', 'content_height'):
        assert abs(actual[field]-legacy[field]) < 0.02, (field, actual[field], legacy[field])
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    for raw in (output/'native').glob('*.rgba'):
        pixels = read_rgba(raw, size)
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', size, pixels).save(png, compress_level=1)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    receipt.update(legacy_text_and_geometry_match=True, legacy_report=str(oracle),
                   legacy_report_sha256=hashlib.sha256(oracle.read_bytes()).hexdigest(),
                   rmlui_diagnostics_clean=True, viewport_size=list(size), process_exit_code=0, original_visual_parity=False)
    receipt['source_help_catalog'] = help_catalog
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'oracle', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--size', type=parse_size, default=(800, 600))
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.oracle, args.output, args.size)
