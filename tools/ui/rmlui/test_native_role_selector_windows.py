"""Validate the native RmlUi RoleSelector against original party/item services."""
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
    sources = [game_root/name for name in ('gamedata/ui.cpk', 'save/0.dat', 'save/0.png', 'config.cfg', 'pal4.set')]
    before = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    executable = build/'Release/pal4_native_rmlui_role_selector_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['party_sizes'] == [0, 1, 2, 3, 4]
    for field in ('source_geometry', 'independent_owner_views', 'callback_owner_retirement', 'legacy_layout_absent', 'source_release_tracking', 'cancel_release_navigation', 'legacy_hidden_and_nonmodal', 'original_sort_and_stats',
                  'keyboard_and_mouse', 'callback_replacement_and_lifetime', 'exception_propagation',
                  'all_original_cure_records', 'single_party_and_exhausted_items',
                  'stale_inventory_and_replacement_owner', 'document_release', 'normal_ui_stop'):
        assert receipt[field], field
    stdout = (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    assert 'PASS: actual original single/party Property effects' in stdout
    assert receipt['original_dll_reference_controls'] == 56
    for count in range(5):
        assert len(json.loads((output/f'native/oracle-{count}.json').read_text(encoding='utf-8'))) == 56
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert {p.stem for p in captures} == {f'party-{i}' for i in range(5)}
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
                   asset_directory=str(assets), asset_manifest_sha256=digest(assets/'manifest.json'))
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
