"""Verify the injected native SaveWindow and original-DLL geometry without writing source saves."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    output.mkdir(parents=True)
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    sources += sorted(p for p in (game_root/'save').glob('*') if p.is_file() and p.suffix in ('.dat', '.png'))
    def hashes():
        return {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources}
    before = hashes()
    jobs = [('original', 'pal4_native_slot_list_oracle.exe', [str(game_root), str(output/'original'), '--save']),
            ('modern', 'pal4_native_rmlui_save_window_tests.exe', [str(game_root), str(assets), str(output/'modern')])]
    for name, executable, arguments in jobs:
        with (output/(name+'-stdout.log')).open('wb') as stdout, (output/(name+'-stderr.log')).open('wb') as stderr:
            subprocess.run([str(build/'Release'/executable), *arguments], stdout=stdout, stderr=stderr,
                           check=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
    legacy = json.loads((output/'original/geometry.json').read_text())
    actual = json.loads((output/'modern/geometry.json').read_text())
    assert legacy['status'] == 'passed' and legacy['backend'] == 'cegui-dll'
    assert all(abs(a-b) < 0.02 for a, b in zip(actual['area'], legacy['area'], strict=True))
    assert abs(actual['page_size']-legacy['page_size']) < 0.02
    assert abs(actual['row_height']-legacy['page_size']/4) < 0.02
    receipt = json.loads((output/'modern/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['pages'] == 10
    for flag in ('original_save_services_reused', 'cancel_and_confirm', 'empty_slot_selectable', 'settings_before_save',
                 'failed_show_rollback', 'document_and_owner_release', 'ordinary_mouse_and_wheel'):
        assert receipt[flag], flag
    diagnostics = [line for line in (output/'modern/rmlui.log').read_text().splitlines() if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    for directory in ('original', 'modern'):
        for raw in (output/directory).glob('*.rgba'):
            pixels = raw.read_bytes()
            assert len(pixels) == 800*600*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', (800, 600), pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    assert before == hashes(), 'Source resources/settings/saves changed'
    receipt.update(original_save_geometry_match=True, original_sources_unchanged=True, source_sha256=before,
                   hidden_window=True, rmlui_diagnostics_clean=True, all_ui_migrated=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps({k:v for k,v in receipt.items() if k != 'source_sha256'}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
