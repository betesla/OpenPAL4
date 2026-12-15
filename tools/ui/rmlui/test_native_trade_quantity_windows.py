"""Validate source Trade quantity presentation with original timer/total services."""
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
    sources = [game_root/'gamedata/ui.cpk', game_root/'gamedata/gamedb.db', game_root/'config.cfg', game_root/'pal4.set']
    # The database may live in a packed archive; only hash actual source files.
    sources = [p for p in sources if p.is_file()]
    hashes = {str(p): digest(p) for p in sources}
    before = desktop()
    output.mkdir(parents=True)
    command = [str(build/'Release/pal4_native_rmlui_trade_quantity_view_tests.exe'), str(game_root), str(assets), str(output/'native')]
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run(command, stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    oracle = json.loads((output/'native/oracle.json').read_text(encoding='utf-8'))
    assert oracle['events'] == ['press', 'changed', 'release']
    assert oracle['row_height'] == 27 and oracle['left'][2:] == oracle['right'][2:] == [22, 20]
    assert oracle['text'][2:] == [15, 20]
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed' and receipt['quantity_rows'] == 24
    for key in ('source_geometry', 'source_event_order', 'original_repeat_timer', 'original_total_price',
                'cancel_outside_disabled', 'hidden_disabled_replaced_cancel', 'scroll_identity', 'close_reopen', 'callback_close_and_exception'):
        assert receipt[key], key
    assert not receipt['actual_transactions'] and not receipt['production_trade_view']
    assert not [line for line in (output/'native/rmlui.log').read_text(encoding='utf-8').splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list(output.rglob('*.rgba'))
    assert len(captures) == 4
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
    receipt.update(normal_ui_stop=True, source_files_unchanged=True, source_hashes=hashes, framebuffer_captures=len(captures),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   executable_sha256=digest(build/'Release/pal4_native_rmlui_trade_quantity_view_tests.exe'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
