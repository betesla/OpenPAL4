"""Validate shared SystemSetting Save/Load panel lifecycle on a hidden native device."""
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
    executable = build/'Release/pal4_native_rmlui_system_storage_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['legacy_layout_absent'] and receipt['source_control_count'] == 63
    assert receipt['input_owner_replacement'] and receipt['synchronous_rebound_input']
    assert receipt['status'] == 'passed' and receipt['save_and_load_modes']
    assert receipt['ten_pages_each_mode'] and receipt['typed_row_slots']
    assert receipt['shared_document_close_reopen'] and receipt['pixel_restoration'] and receipt['normal_ui_stop']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert {p.stem for p in captures} == {'save', 'load', 'save-reopened', 'load-reopened'}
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
                   original_visual_parity=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
