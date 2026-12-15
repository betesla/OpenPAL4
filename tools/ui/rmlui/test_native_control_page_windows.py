"""Validate scalar Magic presentation against original DLL geometry/targeting."""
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
    executable = build/'Release/pal4_native_rmlui_control_page_tests.exe'
    paths = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in paths}
    output.mkdir(parents=True)
    before = desktop()
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in paths}
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed'
    assert receipt['original_dll_target_samples'] == 6*23*23
    for field in ('source_stunt_relative_geometry', 'synchronous_activation', 'disabled_and_cancel',
                  'rich_pixels_restore', 'reopen_pixels_restore', 'normal_ui_stop'):
        assert receipt[field], field
    log = (output/'native/rmlui.log').read_text()
    assert not [line for line in log.splitlines() if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list((output/'native').glob('*.rgba'))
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
    receipt.update(source_hashes=hashes, source_files_unchanged=True, executable_sha256=digest(executable),
                   asset_manifest_sha256=digest(assets/'manifest.json'), framebuffer_captures=len(captures),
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
