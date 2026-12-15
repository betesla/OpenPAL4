"""Verify real Windows player audio controls, save, and cold reader/view.

Private copies retain all committed settings bytes across restart. The existing
application explicitly mutes automated runs independently of UI volumes.
"""
import argparse
import json
from pathlib import Path
import shutil
from test_native_game_windows import digest
from test_native_settings_persistence_windows import clone, launch


def run(build, baseline, output):
    build, baseline, output = (Path(p).resolve() for p in (build, baseline, output))
    if output.exists():
        raise FileExistsError(output)
    executable = build/'Release/pal4_renderware_application_entry_native_tests.exe'
    source_files = [baseline/'pal4.set', baseline/'config.cfg', baseline/'gamedata/ui.cpk', baseline/'save/0.dat']
    hashes = {str(p): digest(p) for p in source_files}
    output.mkdir(parents=True)
    write_case = output/'write'
    install = clone(baseline, write_case)
    shutil.copy2(executable, install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', install/f'save/0.{suffix}')
    write = launch(write_case, 'audio-write')
    assert 'Native audio startup: master=0; automated=1' in (write_case/'stdout.log').read_text(encoding='utf-8')
    assert write['gameplay']['verified_audio_actions'] == 5
    audio = write['before_exit']['audio']
    assert abs(audio[0]-.11) < 1e-6 and abs(audio[1]-.2) < 1e-6
    assert write['settings_before_sha256'] != write['settings_after_sha256']
    read_case = output/'read'
    read_install = clone(install, read_case)
    for suffix in ('dat', 'png'):
        shutil.copy2(install/f'save/0.{suffix}', read_install/f'save/0.{suffix}')
    read = launch(read_case, 'audio-read', expected_audio=audio)
    assert 'Native audio startup: master=0; automated=1' in (read_case/'stdout.log').read_text(encoding='utf-8')
    assert read['gameplay']['verified_audio_actions'] == 0
    assert read['settings_before_sha256'] == write['settings_after_sha256']
    assert read['settings_after_sha256'] == read['settings_before_sha256']
    assert read['loaded'] == write['before_exit'] == read['before_exit']
    assert hashes == {str(p): digest(p) for p in source_files}
    receipt = dict(status='passed', scope='Windows RmlUi actual audio controls and cold persistence',
                   committed_audio=audio, actual_miles_levels_verified=True,
                   restart_settings_not_normalized=True, source_files_unchanged=True,
                   source_hashes=hashes, executable_sha256=digest(executable),
                   checks=[dict(receipt=str(output/name/'acceptance.json'), sha256=digest(output/name/'acceptance.json'))
                           for name in ('write', 'read')], all_ui_migrated=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.baseline, args.output)
