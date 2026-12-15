"""Validate Main, Loading and Save startup without legacy widget resources.

The hidden component owns no gameplay scene. Actual game flows must be tested
separately with the same application build; this receipt does not prove IME,
editable text fields, other platforms, or retirement of all CEGUI input.
"""
import argparse
import json
import subprocess
import shutil
from pathlib import Path
from test_native_game_windows import digest, desktop
from check_native_session_build import inspect


def run(build, game_root, assets, output):
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    freshness = inspect(build)
    if freshness['stale_objects']:
        raise RuntimeError('Stale native session ABI objects; run check_native_session_build.py')
    if output.exists():
        raise FileExistsError('Use a new source startup evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    executable = build/'Release/pal4_native_rmlui_source_startup_tests.exe'
    output.mkdir(parents=True)
    # Retain generated layouts/metrics, but prove the host cannot read exported
    # dynamic font faces or their catalog. Source package stays read-only.
    runtime_assets = output/'runtime-assets'
    shutil.copytree(assets, runtime_assets, ignore=shutil.ignore_patterns('fonts.txt', '*.ttf', '*.ttc', '*.otf'))
    assert not (runtime_assets/'fonts.txt').exists()
    assert not any(p.suffix.lower() in ('.ttf', '.ttc', '.otf') for p in runtime_assets.rglob('*'))
    before = desktop()
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(runtime_assets), str(output/'native')],
                       cwd=output, stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed' and receipt['main_source_controls'] > 0 and receipt['save_source_controls'] > 0
    for field in ('legacy_main_save_controls', 'legacy_asset_loads', 'legacy_texture_loads', 'legacy_glyph_creates', 'legacy_renderer_calls'):
        assert receipt[field] == 0, field
    for field in ('hidden_window', 'source_reader_before_presentation', 'foreign_root_rejected', 'main_close_reopen', 'loading', 'save_close_reopen', 'independent_reader_without_ui_dlls', 'source_path_contract', 'private_thumbnails', 'legacy_source_bytes_equal', 'reader_stop_restart'):
        assert receipt[field], field
    assert not receipt['compatibility_system_retained']
    assert receipt['ordinary_prompt_kinds'] == 2
    assert receipt['ordinary_lifecycle_profiles'] == 4 and receipt['ordinary_duplicate_rejected'] and receipt['ordinary_legacy_bootstrap_rejected']
    for field in ('legacy_system_present','legacy_renderer_present','legacy_provider_address','legacy_module_loaded'):
        assert not receipt[field], field
    assert not receipt['legacy_package_assets_bound']
    assert receipt['ordinary_root_owner'] and receipt['ordinary_parent_validation']
    assert not receipt['legacy_desktop_present'] and not receipt['legacy_gui_sheet_present']
    assert not receipt['legacy_default_sound_sink']
    assert not receipt['legacy_default_font'] and not receipt['widget_dll_loaded']
    assert not receipt['actual_gameplay'] and not receipt['all_ui_migrated']
    from PIL import Image
    raw = output/'native/main.rgba'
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
    receipt.update(source_dynamic_fonts_without_exported_faces=True, source_font_failure_retry=True,
                   build_freshness=freshness, source_hashes=hashes, source_files_unchanged=True,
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
