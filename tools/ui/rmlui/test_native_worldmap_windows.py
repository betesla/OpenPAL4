"""Validate original WorldMap controllers through the production RmlUi factory."""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop
from native_capture import parse_size, read_rgba


def run(build, game_root, assets, output, size=(800,600)):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new WorldMap evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    before = desktop()
    executable = build/'Release/pal4_native_rmlui_worldmap_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native'), *map(str,size)],
                       stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text())
    assert receipt['status'] == 'passed' and receipt['source_controls'] == 22
    assert receipt['flight_ticks'] > 0 and receipt['prepared_destination'] == 'Q05'
    for key in ('source_geometry', 'source_visibility', 'modal_without_legacy_target', 'legacy_layout_absent', 'pointer_release_navigation', 'sequence_name_matches_original', 'locked_destination', 'confirmation_cancel', 'pointer_cancel', 'original_flight_bits', 'direction_sequence', 'close_reopen_retirement'):
        assert receipt[key], key
    assert not receipt['actual_sdk_initializer'] and not receipt['actual_destination_loading']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert len(captures) == receipt['captures'] == 4
    for raw in captures:
        pixels = read_rgba(raw,size)
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', size, pixels).save(png,compress_level=1)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    receipt.update(normal_ui_stop=True, viewport_size=list(size), source_hashes=hashes, source_files_unchanged=True,
                   asset_manifest_sha256=digest(assets/'manifest.json'), executable_sha256=digest(executable),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input',
                                            before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--size',type=parse_size,default=(800,600))
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output,args.size)
