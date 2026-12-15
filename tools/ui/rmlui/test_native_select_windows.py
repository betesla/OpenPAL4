"""Validate original SelectDialog controllers through the production RmlUi factory."""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new SelectDialog evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    before = desktop()
    executable = build/'Release/pal4_native_rmlui_select_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['source_layout_cases'] == 6
    assert receipt['actual_pointer_actions'] == 1
    for key in ('script_default_escape', 'original_keyboard_navigation',
                'modal_without_legacy_target', 'legacy_layout_absent', 'legacy_dynamic_controls_absent', 'pointer_release_navigation', 'dynamic_rows_reused',
                'cancel_preserves_selection', 'close_reopen_retirement'):
        assert receipt[key], key
    assert not receipt['game_script_integration']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert len(captures) == receipt['captures'] == 2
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
    receipt.update(normal_ui_stop=True, source_hashes=hashes, source_files_unchanged=True,
                   asset_manifest_sha256=digest(assets/'manifest.json'), executable_sha256=digest(executable),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input',
                                            before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
