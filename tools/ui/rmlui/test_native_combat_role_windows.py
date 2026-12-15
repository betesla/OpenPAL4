"""Validate original Combat Role construction through the production RmlUi view."""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new Combat Role evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    before = desktop()
    executable = build/'Release/pal4_native_rmlui_combat_role_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        process = subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                                 stdout=stdout, stderr=stderr, check=False, timeout=90,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    unchanged = hashes == {str(p): digest(p) for p in sources}
    uninterrupted = before['last_input'] == after['last_input']
    observation = dict(status='preserved' if uninterrupted and before == after else
                       'inconclusive_concurrent_input' if not uninterrupted else 'changed',
                       before=before, after=after)
    # Failed differential runs remain evidence, without an acceptance receipt.
    attempt = dict(exit_code=process.returncode, source_files_unchanged=unchanged,
                   source_hashes=hashes, executable_sha256=digest(executable),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   desktop_observation=observation)
    (output/'attempt.json').write_text(json.dumps(attempt, ensure_ascii=False, indent=2), encoding='utf-8')
    assert unchanged
    if uninterrupted:
        assert before == after
    process.check_returncode()
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['source_controls'] == 61
    assert receipt['legacy_layout_absent'] and receipt['source_layout_controls'] == 71
    assert receipt['source_geometry_controls'] == 71 and receipt['source_font_format_controls'] == 9
    assert receipt['live_owner_retirement_rejected'] and receipt['duplicate_owner_preserved']
    assert receipt['geometry_controls'] == 61 and receipt['bar_widths'] == 9
    assert receipt['bitmap_controls'] == 9 and receipt['pointer_callbacks'] == 4
    assert not receipt['game_click_consumers']
    assert not receipt['actual_battle'] and not receipt['all_ui_migrated']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert len(captures) == 2
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    receipt.update(normal_ui_stop=True, source_hashes=hashes, source_files_unchanged=True,
                   asset_manifest_sha256=digest(assets/'manifest.json'), executable_sha256=digest(executable),
                   desktop_observation=observation)
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
