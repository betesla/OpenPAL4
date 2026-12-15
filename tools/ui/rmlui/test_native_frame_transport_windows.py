"""Validate selected GUI, time and world mouse transport without the DLL engine.

The hidden component owns no gameplay scene. Actual game flows must be tested
separately with the same application build; this receipt does not prove IME,
editable text fields, other platforms, or retirement of all CEGUI input.
"""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop
from check_native_session_build import inspect


def run(build, game_root, assets, output):
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    freshness = inspect(build)
    if freshness['stale_objects']:
        raise RuntimeError('Stale native session ABI objects; run check_native_session_build.py')
    if output.exists():
        raise FileExistsError('Use a new frame transport evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    executable = build/'Release/pal4_native_rmlui_frame_transport_tests.exe'
    output.mkdir(parents=True)
    before = desktop()
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       cwd=output, stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed' and receipt['world_mouse_messages'] == 8
    for field in ('modern_time_dll_updates', 'modern_mouse_dll_events', 'modern_legacy_renderer_calls'):
        assert receipt[field] == 0, field
    for field in ('hidden_window', 'legacy_time_observed', 'world_mouse_pass_through', 'os_capture_unchanged', 'cached_gui_retired', 'legacy_reference_root_ignored', 'direct_backend_rgba_equal', 'gpu_vertex_format_restored', 'ordinary_overlay_pixels', 'empty_overlay_draws_nothing'):
        assert receipt[field], field
    assert receipt['gpu_render_states'] == 6
    assert not receipt['actual_gameplay'] and not receipt['all_ui_migrated']
    from PIL import Image
    raw = output/'native/menu.rgba'
    pixels = raw.read_bytes()
    assert len(pixels) == 800*600*4
    png = raw.with_suffix('.png')
    Image.frombytes('RGBA', (800, 600), pixels).save(png)
    assert Image.open(png).convert('RGBA').tobytes() == pixels
    raw.unlink()
    diagnostics = [line for line in (output/'native/rmlui.log').read_text(encoding='utf-8').splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    receipt.update(build_freshness=freshness, source_hashes=hashes, source_files_unchanged=True,
                   executable_sha256=digest(executable), asset_manifest_sha256=digest(assets/'manifest.json'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
