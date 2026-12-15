"""Exercise actual save-point input, real file-open rejection and same-page retry.

Only a cloned private slot is made read-only. The actual writer determines the
failure; the test never replaces its return value or serializes a synthetic save.
"""
import argparse
import json
from pathlib import Path
import shutil
import stat
import struct
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest
from pal4_settings_voice import enable_dialogue_voice


def run(build, baseline, output, embedded=False):
    build, baseline, output = (Path(p).resolve() for p in (build, baseline, output))
    if output.exists():
        raise FileExistsError(output)
    names = ('config.cfg', 'pal4.set', 'gamedata/ui.cpk', 'save/0.dat', 'save/0.png')
    source_hashes = {str(baseline/n): digest(baseline/n) for n in names}
    output.mkdir(parents=True)
    case = output/'save-retry'
    install = clone(baseline, case)
    executable = build/'Release/pal4_renderware_application_entry_native_tests.exe'
    shutil.copy2(executable, install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', install/f'save/0.{suffix}')
    slot = install/'save/0.dat'
    before = digest(slot)
    slot.chmod(stat.S_IREAD)
    try:
        settings = (install/'pal4.set').read_bytes()
        _, voice = enable_dialogue_voice(bytearray(settings))
        audio = struct.unpack_from('<ff', settings, voice['offset']+1)
        receipt = launch(case, 'system-save-retry' if embedded else 'save-retry', expected_audio=audio)
        gameplay = (json.loads((install/'runtime/system-save.json').read_text(encoding='utf-8'))
                    if embedded else receipt['gameplay'])
        assert gameplay['actual_embedded_save' if embedded else 'actual_game_save'] and gameplay['save_count'] == 1
        assert gameplay['file_open_failure_verified'] and gameplay['rejected_saves'] == 1
        assert gameplay['same_page_retry'] and gameplay['cancel_preserves_files']
        assert not slot.stat().st_file_attributes & stat.FILE_ATTRIBUTE_READONLY
        assert digest(slot) != before and receipt['normal_shutdown_verified']
        # Read the actual newly written archive through a new ordinary title
        # Load process, retaining committed settings byte for byte. The general
        # System options fixture requires muted initial slider positions and is
        # not a valid cold-read verifier after it has persisted nonzero audio.
        cold_case = output/'cold-load'
        cold_install = clone(install, cold_case)
        for suffix in ('dat', 'png'):
            shutil.copy2(install/f'save/0.{suffix}', cold_install/f'save/0.{suffix}')
        cold = launch(cold_case, 'load', expected_audio=receipt['before_exit']['audio'])
        assert cold['normal_shutdown_verified']
        assert cold['gameplay']['actual_archive_restore'] and cold['gameplay']['loaded_slot'] == 0
        assert cold['settings_before_sha256'] == receipt['settings_after_sha256']
        assert digest(cold_install/'save/0.dat') == digest(slot)
        result = dict(status='passed', scope='actual save open failure, same-page retry and cold Load',
                      save_receipt=str(case/'acceptance.json'), cold_receipt=str(cold_case/'acceptance.json'),
                      executable_sha256=receipt['executable_sha256'], embedded=embedded,
                      source_files_unchanged=True, source_hashes=source_hashes, all_ui_migrated=False)
        assert result['executable_sha256'] == cold['executable_sha256']
    except Exception as error:
        (output/'failure.json').write_text(json.dumps(dict(status='failed', error=str(error)), indent=2), encoding='utf-8')
        raise
    finally:
        slot.chmod(stat.S_IREAD | stat.S_IWRITE)
        assert source_hashes == {str(baseline/n): digest(baseline/n) for n in names}, 'source install changed'
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--embedded', action='store_true', help='Exercise System embedded Save instead of the independent save-point page')
    run(**vars(parser.parse_args()))
