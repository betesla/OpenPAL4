"""Compare original Trade record pages and navigation through DLL and value views."""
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
    exe = build/'Release/pal4_native_rmlui_trade_record_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(exe), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=180,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in paths}
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    cases = json.loads((output/'native/cases.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed'
    assert len(cases) == receipt['compared_states'] > 2000
    shops = {s['shop'] for s in cases} - {'sell', 'switch'}
    assert len(shops) == 39
    assert receipt['keyboard_cases'] == len(shops)*2*4
    assert {s['profile'] for s in cases} == {0, 1, 2, 3}
    assert {s['selected'] for s in cases if s['group'] == 2 and s['rows']} == {0, 1, 2}
    assert {s['category'] for s in cases if s['group'] == 0 and s['stage'] == 'direct'} == set(range(8))
    assert receipt['empty_states'] and receipt['dimmed_cells'] and receipt['worn_cells']
    assert receipt['mapped_price_states'] and receipt['compared_cells'] > 1000
    for key in ('source_record_values', 'source_hover_details', 'source_model_comparison_requests',
                'source_navigation', 'three_owner_switches',
                'pointer_input', 'failure_retry', 'close_reopen', 'no_legacy_value_rows'):
        assert receipt[key], key
    assert not receipt['actual_transactions'] and not receipt['production_trade_view']
    assert not receipt['actual_model_comparison_rendering']
    hover_cases = [s for s in cases if s['stage'].startswith('hover-')]
    assert len(hover_cases) > 1000
    assert {s['group'] for s in hover_cases} == {0, 1, 2}
    assert any(s['shop'] == 'sell' and s['group'] == 1 for s in hover_cases)
    assert any(s['stage'] == 'invalid-hover' for s in cases)
    assert not [line for line in (output/'native/rmlui.log').read_text(encoding='utf-8').splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list(output.rglob('*.rgba'))
    assert len(captures) == receipt['framebuffer_captures'] == 6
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
    receipt.update(source_files_unchanged=True, source_hashes=hashes, normal_ui_stop=True,
                   original_shop_count=len(shops), hover_states=len(hover_cases), executable_sha256=digest(exe),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
