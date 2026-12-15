"""Validate original HUD display controllers through the production RmlUi factory."""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new HUD display evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    before = desktop()
    executable = build/'Release/pal4_native_rmlui_hud_display_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text())
    original_order = json.loads((output/'native/hud-original-pointer-order.json').read_text())
    assert original_order == ['press', 'activate', 'release'], original_order
    assert receipt['scalar_gesture_cases'] == 17
    assert receipt['status'] == 'passed' and receipt['stat_states'] == 363 and receipt['movement_modes'] == 3
    minimap = json.loads((output/'native/minimap-display.json').read_text())
    assert minimap['source_geometry_controls'] == 10
    for key in ('null_module_source_resources', 'stable_source_resource_ids', 'unbound_source_resource_rejected', 'source_geometry_equal', 'source_frame_coverage', 'dual_image_routing', 'legacy_route', 'duplicate_owner_rejected', 'close_reopen'):
        assert minimap[key], key
    assert not minimap['game_minimap_enabled']
    for key in ('original_image_identity', 'original_blink_state', 'original_tint_values', 'partial_button_skin', 'source_root_maximum', 'close_reopen_pixels'):
        assert receipt[key], key
    assert not receipt['game_hud_enabled'] and not receipt['hud_pointer_actions'] and not receipt['minimap_migrated']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert receipt['captures'] == 3 and len(captures) == 5
    retired = json.loads((output/'native/hud-source-retirement.json').read_text(encoding='utf-8'))
    assert retired['status'] == 'passed' and retired['source_controls'] == retired['original_geometry_controls'] == 22
    for field in ('all_source_controls_absent', 'source_parent_conversion', 'synchronous_input', 'hide_cancels_input', 'reopen_pixels', 'identity_retirement', 'normal_ui_stop'):
        assert retired[field], field
    assert not retired['actual_gameplay_actions']
    assert not [line for line in (output/'native/source-rmlui.log').read_text().splitlines() if line.startswith(('0:', '1:', '2:', '3:'))]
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
    receipt.update(source_object_retirement=retired, minimap_display=minimap, original_pointer_order=original_order, normal_ui_stop=True, source_hashes=hashes, source_files_unchanged=True,
                   asset_manifest_sha256=digest(assets/'manifest.json'), minimap_layout_sha256=digest(assets/'layouts/minimap.rml'),
                   stylesheet_sha256=digest(assets/'pal4.rcss'), executable_sha256=digest(executable),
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
