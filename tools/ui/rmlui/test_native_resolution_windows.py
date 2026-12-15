"""Exercise actual Windows player settings at a specified client resolution.

Use an accepted private baseline with save0. Only the copied configuration is
changed; input still travels through the ordinary window-message/game path.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest


def run(build, baseline, output, width, height, system_flow=False):
    build, baseline, output = (Path(p).resolve() for p in (build, baseline, output))
    if width < 800 or height < 600:
        raise ValueError('use a client at least 800x600')
    if output.exists():
        raise FileExistsError(output)
    sources = [baseline/name for name in ('config.cfg', 'pal4.set', 'save/0.dat', 'gamedata/ui.cpk')]
    before = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    case = output/'settings'
    install = clone(baseline, case)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe', install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', install/f'save/0.{suffix}')
    config = bytearray((install/'config.cfg').read_bytes())
    for key, value in (('width', width), ('height', height), ('fullscreen', 0)):
        token = key.encode('ascii')
        assert config.count(token) == 1
        struct.pack_into('<i', config, config.index(token)+len(token), value)
    (install/'config.cfg').write_bytes(config)
    receipt = launch(case, 'system' if system_flow else 'audio-write')
    assert receipt['frame_size'] == (width, height)
    stdout = (case/'stdout.log').read_text(encoding='utf-8')
    assert 'Native responsive UI layout: legacy edge decorations disabled' in stdout
    assert 'Native persistent UI overlay: rendered=2' not in stdout
    if system_flow:
        gameplay = receipt['gameplay']
        assert gameplay['scope'] == 'actual native System main/options/embedded Load'
        for flag in ('pointer_cancel_preserved', 'close_reopen', 'quit_cancel', 'ten_option_callbacks',
                     'actual_miles_stream_volume', 'sfx_drag_cancel', 'options_close_reopen',
                     'embedded_load_actual_restore', 'embedded_page_row_cancel', 'toolbar_pointer_release_navigation'):
            assert gameplay[flag], flag
        drag = json.loads((install/'runtime/system-drag.json').read_text(encoding='utf-8'))
        assert abs(drag['expected_value']-drag['actual_value']) < .0001
        assert abs(drag['expected_left']-drag['actual_left']) < .02
        assert before == {str(p): digest(p) for p in sources}
        result = dict(status='passed', scope='Windows actual System input and embedded Load at client resolution',
                      frame_size=[width, height], source_files_unchanged=True, source_hashes=before,
                      executable_sha256=digest(install/'OpenPAL4-RmlUi.exe'),
                      receipt=str(case/'acceptance.json'), receipt_sha256=digest(case/'acceptance.json'),
                      all_ui_migrated=False, high_dpi_verified=False)
        (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
        print(json.dumps(result), flush=True)
        return
    assert receipt['gameplay']['verified_audio_actions'] == 5
    audio = receipt['before_exit']['audio']
    cold = output/'cold-read'
    cold_install = clone(install, cold)
    for suffix in ('dat', 'png'):
        shutil.copy2(install/f'save/0.{suffix}', cold_install/f'save/0.{suffix}')
    read = launch(cold, 'audio-read', expected_audio=audio)
    assert read['frame_size'] == (width, height)
    assert read['loaded'] == receipt['before_exit'] == read['before_exit']
    assert read['settings_before_sha256'] == receipt['settings_after_sha256'] == read['settings_after_sha256']
    options = output/'options'
    options_install = clone(install, options)
    # Exercise options from the same accepted zero-audio baseline, independently
    # of the committed audio above. Never normalize the cold reader's settings.
    shutil.copy2(baseline/'pal4.set', options_install/'pal4.set')
    for suffix in ('dat', 'png'):
        shutil.copy2(baseline/f'save/0.{suffix}', options_install/f'save/0.{suffix}')
    choices = launch(options, 'write')
    assert choices['frame_size'] == (width, height)
    assert choices['gameplay']['verified_choices'] == 14
    assert before == {str(p): digest(p) for p in sources}
    result = dict(status='passed', scope='Windows actual settings input and audio at client resolution',
                  frame_size=[width, height], source_files_unchanged=True,
                  source_hashes=before, executable_sha256=digest(install/'OpenPAL4-RmlUi.exe'),
                  checks=[dict(receipt=str(output/name/'acceptance.json'), sha256=digest(output/name/'acceptance.json'))
                          for name in ('settings', 'cold-read', 'options')],
                  audio_cold_read=True, all_non_audio_choices=True,
                  all_ui_migrated=False, high_dpi_verified=False)
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--width', type=int, required=True)
    parser.add_argument('--height', type=int, required=True)
    parser.add_argument('--system-flow', action='store_true')
    args = parser.parse_args()
    run(args.build, args.baseline, args.output, args.width, args.height, args.system_flow)
