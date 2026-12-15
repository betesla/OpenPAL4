"""Verify real Trade comparison output through original DLL and RmlUi views."""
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
    paths = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in paths}
    before = desktop()
    output.mkdir(parents=True)
    exe = build/'Release/pal4_native_rmlui_trade_comparison_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(exe), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=240,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in paths}
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed' and receipt['compared_states'] > 700
    assert receipt['compared_controls'] == receipt['compared_states']*32
    assert receipt['difference_labels'] and receipt['dimmed_icons']
    assert receipt['actual_model_rendering'] and receipt['model_pixels'] > 0
    assert not receipt['original_camera_equivalence']
    assert receipt['independent_refresh_oracles'] > 100
    assert receipt['source_comparison_values'] and receipt['source_icon_tints'] and receipt['close_reopen']
    assert not receipt['production_trade_view'] and not receipt['actual_transactions']
    assert not [line for line in (output/'native/rmlui.log').read_text(encoding='utf-8').splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list(output.rglob('*.rgba'))
    assert len(captures) == receipt['framebuffer_captures'] == 10
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    assert (output/'native/comparison-before-reopen.png').read_bytes() == (output/'native/comparison-reopened.png').read_bytes()
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    receipt.update(source_files_unchanged=True, source_hashes=hashes, normal_ui_stop=True,
                   executable_sha256=digest(exe), asset_manifest_sha256=digest(assets/'manifest.json'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
