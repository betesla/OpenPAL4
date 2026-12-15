"""Check the real save-card component and native RmlUi Load consumer."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(build, game_root, assets, about_oracle, output):
    from PIL import Image
    from test_native_about_windows import run as run_menu
    build, game_root, assets, about_oracle, output = (
        Path(p).resolve() for p in (build, game_root, assets, about_oracle, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    output.mkdir(parents=True)
    sources = [game_root/'gamedata/ui.cpk', game_root/'save/0.dat', game_root/'save/0.png']
    before = {str(p): digest(p) for p in sources}
    executable = build/'Release/pal4_native_rmlui_numbered_row_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'card')],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'card/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['original_thumbnail'] and receipt['clipping']
    assert receipt['highlight_restore'] and receipt['component_only']
    diagnostics = [line for line in (output/'card/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'card').glob('*.rgba'))
    assert {p.stem for p in captures} == {'baseline', 'slot0', 'selected', 'restored', 'empty'}
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    run_menu(build, game_root, assets, about_oracle, output/'menu')
    menu = json.loads((output/'menu/acceptance.json').read_text())
    assert menu['rmlui_load_list'] and menu['legacy_load_not_created']
    assert before == {str(p): digest(p) for p in sources}
    receipt.update(original_sources_unchanged=True, source_sha256=before,
                   rmlui_load_list=True, executable_sha256=digest(executable),
                   rmlui_diagnostics_clean=True, original_visual_parity=False, all_ui_migrated=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'about-oracle', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.about_oracle, args.output)
