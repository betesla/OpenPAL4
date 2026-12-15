"""Validate System overlay services, input and lifecycle on a hidden native device."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from check_native_session_build import inspect


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    repository = Path(__file__).resolve().parents[3]
    freshness = [inspect(build), inspect(build, repository/'game/core/base/system_overlay_view.h'),
                 inspect(build, repository/'game/ui/rmlui/include/pal4/rmlui/system_overlay_view.h')]
    if any(check['stale_objects'] for check in freshness):
        raise RuntimeError('Stale SystemOverlay interface consumers; rebuild audited targets')
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set', game_root/'save/0.dat', game_root/'save/0.png']
    before = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    executable = build/'Release/pal4_native_rmlui_system_overlay_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=60,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed' and receipt['original_money_clock_services']
    for key in ('actual_original_feedback', 'shortcut_feedback_no_hover', 'feedback_before_raw_release',
                'callback_error_release', 'replacement_release_suppressed', 'help_precise_source_masks',
                'help_precise_pointer_targets', 'help_transparent_gestures', 'help_native_capture_filter',
                'help_mask_release_reload', 'cancel_preserves_document_order', 'base_canvas_overlay_access'):
        assert receipt[key], key
    assert receipt['legacy_layouts_absent'] and receipt['owner_replacement_cancels_gesture']
    assert receipt['toolbar_legacy_layout_absent'] and receipt['seven_original_toolbar_callbacks']
    assert receipt['seven_source_shortcuts'] and receipt['disabled_shortcut_preserved']
    assert receipt['source_navigation_skip_disabled'] and receipt['hidden_shortcut_preserved']
    assert receipt['source_hover_activity'] and receipt['source_pointer_release_order'] and receipt['cancel_release_keyboard']
    assert receipt['help_close_original_events'] and receipt['toolbar_semantic_click']
    assert receipt['disabled_and_cancel_preserved'] and receipt['canvas_input_passes_through']
    assert receipt['reopen_pixel_restoration'] and receipt['normal_ui_stop']
    diagnostics = [line for line in (output/'native/rmlui.log').read_text(encoding='utf-8').splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    captures = list((output/'native').glob('*.rgba'))
    assert {p.stem for p in captures} == {'visible', 'reopened', 'cancelled'}
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    original = (output/'native/original-help-alpha.txt').read_text(encoding='utf-8').splitlines()
    modern = (output/'native/modern-help-alpha.txt').read_text(encoding='utf-8').splitlines()
    view_hits = (output/'native/view-help-alpha.txt').read_text(encoding='utf-8').splitlines()
    assert len(original) == 6 and original == modern
    width, height = map(int, original[0].split())
    samples = (width+2)*(height+2)
    assert all(len(bits) == samples for bits in original[1:])
    assert len(view_hits) == 3 and view_hits == original[1:4]
    gestures = json.loads((output/'native/help-alpha-gestures.json').read_text(encoding='utf-8'))
    assert gestures['original_gesture_event_counts'] == [0, 0, 0]
    receipt.update(original_help_mask_samples=4*samples, original_help_target_samples=samples,
                   modern_help_hit_samples=3*samples, help_gesture_samples=gestures)
    assert before == {str(p): digest(p) for p in sources}
    receipt.update(build_freshness=freshness, original_sources_unchanged=True, source_sha256=before,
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
