"""Compare original prompt order and source inventory/role feedback, silently.

This component records requests without playing audio. Real game/audio service
regressions are separate; specialized page families still require migration.
"""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop
from check_native_session_build import inspect


def run(build, game_root, assets, output):
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    repository = Path(__file__).resolve().parents[3]
    feedback_headers = (
        repository / 'game/ui/game/popup_menu_view.h',
        repository / 'game/ui/game/role_selector_view.h',
    )
    freshness = [inspect(build)] + [inspect(build, path) for path in feedback_headers]
    if any(check['stale_objects'] for check in freshness):
        raise RuntimeError('Stale feedback interface consumers; rebuild audited targets')
    if output.exists():
        raise FileExistsError('Use a new specialized feedback evidence directory')
    sources = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in sources}
    executable = build/'Release/pal4_native_rmlui_specialized_feedback_tests.exe'
    output.mkdir(parents=True)
    before = desktop()
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(executable), str(game_root), str(assets), str(output/'native')],
                       cwd=output, stdout=stdout, stderr=stderr, check=True, timeout=90,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in sources}
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed'
    for field in ('actual_original_prompt_order', 'prompt_activate_enter_escape',
                  'property_equipment_buttons_lists', 'disabled_denial', 'button_feedback_before_raw_release', 'list_release_before_click',
                  'row_rebuild_suppression', 'replacement_cancellation', 'close_reopen',
                  'role_static_image_silent', 'role_last_owner_retirement',
                  'popup_original_feedback', 'selector_default_feedback'):
        assert receipt[field], field
    assert receipt['legacy_asset_loads'] == 0
    assert not receipt['actual_audio'] and not receipt['actual_gameplay'] and not receipt['all_ui_migrated']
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
