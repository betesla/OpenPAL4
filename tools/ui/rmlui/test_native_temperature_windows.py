"""Exercise the actual Windows temperature owner and RmlUi from SDK callbacks.

Uses explicit floor-color samples in a private loaded player; not natural snow/
hot-map story acceptance. Original data and settings remain read-only.
"""
import argparse
import json
from pathlib import Path
import shutil
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest


def run(build, baseline, output):
    build, baseline, output = (Path(p).resolve() for p in (build, baseline, output))
    if output.exists():
        raise FileExistsError(output)
    sources = [baseline/name for name in ('config.cfg', 'pal4.set', 'gamedata/ui.cpk', 'save/0.dat', 'save/0.png')]
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    case = output/'player'
    install = clone(baseline, case)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe', install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', install/f'save/0.{suffix}')
    try:
        receipt = launch(case, 'temperature')
        game = receipt['gameplay']
        assert game['scope'] == 'actual SDK temperature owner and ordinary source view'
        assert game['floor_cases'] == 4 and game['source_pointer_geometry_verified']
        assert game['sdk_enable_disable'] and game['reopened'] and game['player_attribute_ticks']
        assert game['world_schedule_verified'] and game['scheduled_world_ticks'] >= 240
        assert game['floor_colour_fixture'] and not game['natural_story_entry']
        assert receipt['normal_shutdown_verified'] and receipt['frame_size'] == (800, 600)
        result = dict(status='passed', gameplay=game, executable_sha256=receipt['executable_sha256'],
                      receipt=str(case/'acceptance.json'), all_ui_migrated=False)
    except Exception as error:
        (output/'failure.json').write_text(json.dumps(dict(status='failed', error=str(error)), indent=2), encoding='utf-8')
        raise
    finally:
        assert hashes == {str(p): digest(p) for p in sources}, 'source files changed'
    result['source_files_unchanged'] = True
    result['source_hashes'] = hashes
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.baseline, args.output)
