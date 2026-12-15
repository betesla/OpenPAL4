"""Follow an original M09 monster script into the migrated status window.

Uses a real source save. The opt-in fixture places the player at a live source
monster; ordinary collision/script updates and keyboard input own the outcome.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
from test_native_settings_persistence_windows import clone, launch
from test_native_game_windows import digest
from pal4_settings_voice import enable_dialogue_voice


def run(build, baseline, game_root, output, archive_slot=30, area=3):
    build, baseline, game_root, output = (Path(p).resolve() for p in (build, baseline, game_root, output))
    if output.exists():
        raise FileExistsError(output)
    if not 0 <= archive_slot < 100:
        raise ValueError('invalid original archive slot')
    sources = [baseline/n for n in ('config.cfg', 'pal4.set', 'gamedata/ui.cpk')]
    sources += [game_root/f'save/{archive_slot}.{suffix}' for suffix in ('dat', 'png')]
    sources += [game_root/'gamedata'/n for n in ('scenedata.cpk', 'script.cpk') if (game_root/'gamedata'/n).is_file()]
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    case = output/'player'
    install = clone(baseline, case)
    shutil.copy2(build/'Release/pal4_renderware_application_entry_native_tests.exe', install/'OpenPAL4-RmlUi.exe')
    for suffix in ('dat', 'png'):
        shutil.copy2(game_root/f'save/{archive_slot}.{suffix}', install/f'save/0.{suffix}')
    settings = (install/'pal4.set').read_bytes()
    _, voice = enable_dialogue_voice(bytearray(settings))
    try:
        receipt = launch(case, 'status-story', expected_audio=struct.unpack_from('<ff', settings, voice['offset']+1), status_story_area=area)
        game = receipt['gameplay']
        contact = json.loads((install/'runtime/status-source-contact.json').read_text(encoding='utf-8'))
        assert game['original_monster_script_entry_verified'] and not game['script_called_directly']
        assert game['bounded_contact_positioning'] and not game['natural_full_route']
        assert contact['source_function'] == game['source_function']
        assert contact['expected_mode'] == game['mode'] and contact['monster_actor']
        assert contact['area'] == str(area) and game['final_area'] == str(area)
        for origin in range(3, area, -1):
            crossing = json.loads((install/f'runtime/status-source-crossing-{origin}.json').read_text(encoding='utf-8'))
            assert crossing['bounded_doorway_positioning'] and not crossing['script_called_directly'] and not crossing['story_written']
        assert receipt['normal_shutdown_verified'] and receipt['frame_size'] == (800, 600)
        assert not contact['visibility_or_story_written'] and game['scene_settled_frames'] >= 30
        assert game['source_crossings'] == 3-area
        assert game['retired_monster_objects'] >= 1
        result = dict(status='passed', gameplay=game, contact=contact,
                      executable_sha256=receipt['executable_sha256'], archive_slot=archive_slot,
                      receipt=str(case/'acceptance.json'), source_hashes=hashes,
                      source_files_unchanged=True, all_ui_migrated=False)
    except Exception as error:
        (output/'failure.json').write_text(json.dumps(dict(status='failed', error=str(error)), indent=2), encoding='utf-8')
        raise
    finally:
        assert hashes == {str(p): digest(p) for p in sources}, 'source files changed'
    (output/'acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'baseline', 'game-root', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--archive-slot', type=int, default=30)
    parser.add_argument('--area', type=int, choices=(1, 2, 3), default=3)
    run(**vars(parser.parse_args()))
