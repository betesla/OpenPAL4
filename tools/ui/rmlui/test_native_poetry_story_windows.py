"""Verify original treehouse scripts, Poetry1, movie and M02 continuation.

Uses a read-only original 11500 checkpoint and explicit source-doorway placement
outdoors. Ordinary input crosses the actual EVF; no synthetic SDK script runs.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest


def run(build, baseline, checkpoint, output):
    build, baseline, checkpoint, output = (Path(p).resolve() for p in (build, baseline, checkpoint, output))
    if output.exists():
        raise FileExistsError(output)
    sources = [baseline/'config.cfg', baseline/'pal4.set', baseline/'gamedata/ui.cpk',
               checkpoint, checkpoint.with_suffix('.png')]
    hashes = {str(p): digest(p) for p in sources}
    assert digest(checkpoint) == 'bc63111d613b436e87ccdf9c8b8a21ebb3e88293b12b151627ee8fc80fb3ca6a'
    output.mkdir(parents=True)
    case = output/'player'
    install = clone(baseline, case)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe', install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(checkpoint.with_suffix('.'+suffix), install/f'save/0.{suffix}')
    config = bytearray((install/'config.cfg').read_bytes())
    for name, value in (('width', 800), ('height', 600), ('fullscreen', 0)):
        token = name.encode('ascii')
        assert config.count(token) == 1
        struct.pack_into('<i', config, config.index(token)+len(token), value)
    (install/'config.cfg').write_bytes(config)
    try:
        receipt = launch(case, 'poetry-story')
        game = receipt['gameplay']
        assert game['scope'] == 'actual original treehouse Poetry1 and Pal4B continuation'
        assert game['source_story'] == 11500 and game['final_story'] == 20200
        assert game['line_pauses'] == 4 and game['poetry_frames'] > 1200
        assert game['same_wait_context'] and game['original_function'] == 'func2005'
        assert game['ordinary_movie_escape'] > 0 and game['bounded_source_doorway_positioning']
        assert not game['synthetic_sdk_script'] and receipt['normal_shutdown_verified']
        assert receipt['frame_size'] == (800, 600)
        result = dict(status='passed', scope=game['scope'], frame_size=[800, 600],
                      gameplay=game, executable_sha256=receipt['executable_sha256'],
                      receipt=str(case/'acceptance.json'), all_ui_migrated=False)
    except Exception as error:
        (output/'failure.json').write_text(json.dumps(dict(status='failed', error=str(error)), indent=2), encoding='utf-8')
        raise
    finally:
        assert hashes == {str(p): digest(p) for p in sources}, 'read-only source changed'
    result['source_files_unchanged'] = True
    result['source_hashes'] = hashes
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'checkpoint', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.baseline, args.checkpoint, args.output)
