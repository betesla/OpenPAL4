"""Compare Mission source DLL geometry and the separate RmlUi component."""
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
    for name, command in (
        ('oracle', [str(build/'Release/pal4_native_mission_list_oracle.exe'), str(game_root), str(output/'oracle')]),
        ('oracle-long', [str(build/'Release/pal4_native_mission_list_oracle.exe'), str(game_root), str(output/'oracle-long'), '--long']),
        ('native', [str(build/'Release/pal4_native_rmlui_mission_view_tests.exe'), str(game_root), str(assets), str(output/'native')]),
    ):
        with (output/(name+'-stdout.log')).open('wb') as stdout, (output/(name+'-stderr.log')).open('wb') as stderr:
            subprocess.run(command, stdout=stdout, stderr=stderr, check=True, timeout=60,
                           creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    original = json.loads((output/'oracle/geometry.json').read_text())
    assert [(r['list'], r['rows']) for r in original] == [('List', 0), ('List', 1), ('List', 6), ('ListStory', 0), ('ListStory', 1)]
    for row in original:
        assert row['column_width'] == 270
        if row['list'] == 'List':
            assert row['area'] == [6, 463, 2, 268] and row['page_size'] == 457
            assert row['row_height'] == (27 if row['rows'] else 0)
        elif row['rows']:
            assert row['area'] == [2, 459, 2, 268] and row['page_size'] == 457 and row['row_height'] == 457
        else:
            assert row['area'] == [2, 437, 2, 268] and row['page_size'] == 435
    long_row = next(row for row in json.loads((output/'oracle-long/geometry.json').read_text()) if row['list'] == 'ListStory' and row['rows'] == 1)
    modern_metrics = json.loads((output/'native/list-metrics.json').read_text())
    assert modern_metrics['rich_long_height'] == long_row['row_height'], (modern_metrics, long_row)
    receipt = json.loads((output/'native/receipt.json').read_text())
    receipt.update(rich_long_height=modern_metrics['rich_long_height'])
    assert receipt['status'] == 'passed'
    for key in ('plain_geometry', 'rich_page_extent', 'availability_pixels', 'row_identity_and_cancel',
                'rebuild_invalidates_press', 'scroll_and_reopen_pixels', 'normal_ui_stop'):
        assert receipt[key], key
    assert not [line for line in (output/'native/rmlui.log').read_text().splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list((output/'native').glob('*.rgba'))
    assert len(captures) == 7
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
    receipt.update(source_hashes=hashes, source_files_unchanged=True, framebuffer_captures=len(captures),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   executable_sha256=digest(build/'Release/pal4_native_rmlui_mission_view_tests.exe'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
