"""Validate original shop selector controllers against their RmlUi presentation."""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    before = desktop()
    command = [str(build/'Release/pal4_native_rmlui_shop_selector_view_tests.exe'), str(game_root), str(assets), str(output/'native')]
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run(command, stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and not receipt['actual_transactions']
    metrics = json.loads((output/'native/case-metrics.json').read_text())
    assert receipt['source_cases'] == len(metrics) and len(metrics) > 100
    for sample in metrics:
        assert sample['mode'] in range(4)
        assert len(sample['source_rectangles']) == len(sample['modern_rectangles']) == 10
        assert all(abs(x-y) < .025 for a,b in zip(sample['source_rectangles'], sample['modern_rectangles']) for x,y in zip(a,b))
    for key in ('legacy_layout_absent', 'pointer_release_navigation', 'source_geometry', 'original_availability', 'navigation_order', 'all_eight_callbacks',
                'source_titles', 'synchronous_input_cancel', 'keyboard_actions', 'close_reopen', 'retirement_guard'):
        assert receipt[key], key
    assert not [line for line in (output/'native/rmlui.log').read_text().splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list(output.rglob('*.rgba'))
    assert len(captures) == 3
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    receipt.update(normal_ui_stop=True, source_hashes=hashes, source_files_unchanged=True, framebuffer_captures=len(captures),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   executable_sha256=digest(build/'Release/pal4_native_rmlui_shop_selector_view_tests.exe'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
