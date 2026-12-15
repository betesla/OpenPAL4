"""Validate Shared popup commands, input and lifecycle on a hidden native device."""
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
    sources = [game_root/'gamedata/ui.cpk', game_root/'save/0.dat', game_root/'save/0.png']
    before = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    executable = build/'Release/pal4_native_rmlui_popup_menu_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['source_geometry']
    assert receipt['legacy_layout_absent'] and receipt['owner_replacement_cancels_press'] and receipt['callback_owner_retirement']
    assert receipt['legacy_root_hidden'] and receipt['disabled_and_cancel']
    assert receipt['keyboard_mouse_original_commands'] and receipt['close_before_dispatch']
    assert receipt['record_growth_and_shared_owners']
    assert receipt['callback_reopen'] and receipt['outside_and_escape_dismiss'] and receipt['parent_activity_preserved']
    assert receipt['reopen_pixel_restoration'] and receipt['normal_ui_stop']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert {p.stem for p in captures} == {'visible', 'reopened'}
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    assert before == {str(p): digest(p) for p in sources}
    receipt.update(original_sources_unchanged=True, source_sha256=before,
                   executable_sha256=digest(executable), rmlui_diagnostics_clean=True,
                   asset_directory=str(assets), asset_manifest_sha256=digest(assets/'manifest.json'),
                   original_visual_parity=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
