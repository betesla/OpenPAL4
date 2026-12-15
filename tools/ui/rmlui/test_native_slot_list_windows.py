"""Check native RmlUi Load controls against an explicit original-DLL geometry oracle."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path
from test_native_about_windows import run as run_menu


def run(build, game_root, assets, about_oracle, load_oracle, output):
    from PIL import Image
    build, game_root, output = (Path(p).resolve() for p in (build, game_root, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    output.mkdir(parents=True)
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    sources += sorted(p for p in (game_root/'save').glob('*') if p.is_file() and p.suffix in ('.dat', '.png'))
    before = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources}
    if load_oracle:
        load_oracle = Path(load_oracle).resolve()
    else:
        with (output/'original-stdout.log').open('wb') as stdout, (output/'original-stderr.log').open('wb') as stderr:
            subprocess.run([str(build/'Release/pal4_native_slot_list_oracle.exe'), str(game_root), str(output/'original')],
                           stdout=stdout, stderr=stderr, check=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
        load_oracle = output/'original/geometry.json'
        raw = output/'original/load.rgba'
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    legacy = json.loads(load_oracle.read_text())
    assert len(legacy['area']) == 4 and legacy['page_size'] > 0
    run_menu(build, game_root, assets, about_oracle, output/'modern')
    receipt = json.loads((output/'modern/acceptance.json').read_text())
    for flag in ('rmlui_load_list', 'legacy_load_not_created', 'load_empty_slot_ignored',
                 'load_thumb_and_focus_cancel', 'rmlui_load_confirmation_cancel_reopen_confirm'):
        assert receipt[flag], flag
    assert receipt['load_pages_tested'] == 10
    actual = json.loads((output/'modern/native/load-list-oracle.json').read_text())
    assert all(abs(a-b) < 0.02 for a, b in zip(actual['area'], legacy['area'], strict=True))
    assert abs(actual['page_size']-legacy['page_size']) < 0.02
    assert abs(actual['row_height']-legacy['page_size']/4) < 0.02
    assert before == {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources}
    receipt.update(original_sources_unchanged=True, source_sha256=before,
                   original_load_geometry_match=True, original_load_oracle=str(load_oracle),
                   original_load_oracle_sha256=hashlib.sha256(load_oracle.read_bytes()).hexdigest(),
                   load_thumbnail_refresh=True, load_saved_position_reopen=True, load_document_release=True,
                   actual_new_game_or_archive_restore=False, original_visual_parity=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps({key: receipt[key] for key in ('status', 'rmlui_load_list', 'load_pages_tested',
          'original_load_geometry_match', 'load_thumbnail_refresh', 'load_document_release', 'original_sources_unchanged')}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'about-oracle', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--load-oracle', help='Use an existing original-DLL report instead of generating one')
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.about_oracle, args.load_oracle, args.output)
