"""Compare Smith source DLL geometry and the separate RmlUi component."""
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
    commands = [(f'oracle-{mode}', [str(build/'Release/pal4_native_smith_list_oracle.exe'), str(game_root), str(output/f'oracle-{mode}'), str(mode)]) for mode in range(3)]
    commands.append(('native', [str(build/'Release/pal4_native_rmlui_smith_list_view_tests.exe'), str(game_root), str(assets), str(output/'native')]))
    for name, command in commands:
        with (output/(name+'-stdout.log')).open('wb') as stdout, (output/(name+'-stderr.log')).open('wb') as stderr:
            subprocess.run(command, stdout=stdout, stderr=stderr, check=True, timeout=90,
                           creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    for mode in range(3):
        original = json.loads((output/f'oracle-{mode}/geometry.json').read_text())
        assert len(original) == 8
        for sample in original:
            assert sample['area'] == [28, 191, 2, 274] and sample['page_size'] == 163
            assert sample['column_widths'] == ([153, 60, 60] if sample['list'] == 'ListPrescription' and mode == 0 else [153, 121])
            assert sample['row_height'] == (27 if sample['rows'] else 0)
            assert sample['document_size'] == sample['rows']*27
            assert sample['header'][2:] == [270, 22]
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['recipe_rows'] > 0
    for key in ('legacy_layout_absent', 'source_geometry', 'original_requirements', 'availability_pixels', 'instance_identity', 'worn_icon_pixels',
                'cancel_and_synchronous_row', 'availability_preserves_state', 'availability_published_without_binding_read', 'document_release_reopen'):
        assert receipt[key], key
    assert not receipt['actual_game_actions'] and not receipt['complete_smith_page']
    assert not [line for line in (output/'native/rmlui.log').read_text().splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list(output.rglob('*.rgba'))
    assert len(captures) == 43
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
    receipt.update(normal_ui_stop=True, source_hashes=hashes, source_files_unchanged=True, framebuffer_captures=len(captures),
                   asset_manifest_sha256=digest(assets/'manifest.json'),
                   executable_sha256=digest(build/'Release/pal4_native_rmlui_smith_list_view_tests.exe'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
