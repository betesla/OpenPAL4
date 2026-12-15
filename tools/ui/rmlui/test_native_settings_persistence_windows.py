"""Verify actual System preferences, quiz completion and movie flags survive exit.

Every process uses a private install. Restart copies retain the committed file
byte for byte; they do not normalize options, volumes or flags before loading.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
from native_exit_receipt import verify_normal_exit
from test_native_game_windows import desktop, digest, run as run_game


def clone(source, case):
    case.mkdir(parents=True)
    install = case/'install'
    shutil.copytree(source, install, symlinks=True,
                    ignore=shutil.ignore_patterns('runtime', 'temp', 'save', 'snapshoot'))
    for name in ('runtime', 'temp', 'save', 'snapshoot'):
        (install/name).mkdir()
    return install


def launch(case, mode, expected_audio=None, *, scene_snapshot=False, status_story_area=None):
    install = case/'install'
    config = (install/'config.cfg').read_bytes()
    def dimension(key):
        token = key.encode('ascii')
        assert config.count(token) == 1
        return struct.unpack_from('<i', config, config.index(token)+len(token))[0]
    frame_size = (dimension('width'), dimension('height'))
    assert all(value > 0 for value in frame_size)
    environment = {k: v for k, v in os.environ.items()
                   if not k.startswith(('PAL4_COMPARE_', 'PAL4_RMLUI_', 'PAL4_NATIVE_')) and k != 'PAL4_UI_BACKEND'}
    environment.update(PAL4_COMPARE_NONACTIVATING='1', PAL4_COMPARE_SCRIPTED_INPUT='1',
                       PAL4_COMPARE_FRAME_STEP_MS='17', PAL4_RMLUI_SMOKE_DIR=str(install/'runtime'),
                       PAL4_NATIVE_CRASH_DUMP_DIR=str(case), TEMP=str(install/'temp'), TMP=str(install/'temp'))
    if scene_snapshot:
        environment['PAL4_NATIVE_SCENE_INTERACTION_SNAPSHOT'] = '1'
    if mode in ('write', 'read', 'audio-write', 'audio-read'):
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_SETTINGS=mode)
    elif mode == 'system':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_SYSTEM='1')
    elif mode == 'load':
        environment['PAL4_RMLUI_SMOKE_LOAD'] = '1'
    elif mode == 'system-save-retry':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_SYSTEM='1',
                           PAL4_RMLUI_SMOKE_SYSTEM_SAVE='1', PAL4_RMLUI_SMOKE_SAVE_OPEN_FAILURE='1')
    elif mode == 'poetry':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_POETRY='1')
    elif mode == 'temperature':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_TEMPERATURE='1')
    elif mode == 'status':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_STATUS='1')
    elif mode == 'status-story':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_STATUS_STORY='1')
        if status_story_area is not None:
            if status_story_area not in (1, 2, 3):
                raise ValueError('invalid source status area')
            environment['PAL4_RMLUI_SMOKE_STATUS_AREA'] = str(status_story_area)
    elif mode == 'quick-view':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_QUICK_VIEW='1')
    elif mode in ('save', 'save-retry'):
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_SAVE='1')
        if mode == 'save-retry':
            environment['PAL4_RMLUI_SMOKE_SAVE_OPEN_FAILURE'] = '1'
    elif mode == 'poetry-story':
        environment.update(PAL4_RMLUI_SMOKE_LOAD='1', PAL4_RMLUI_SMOKE_POETRY_STORY='1')
    elif mode == 'quiz':
        environment['PAL4_RMLUI_SMOKE_QUIZ'] = '1'
    elif mode == 'title':
        environment['PAL4_RMLUI_SMOKE_EXIT_MENU'] = '1'
    elif mode == 'legacy':
        environment['PAL4_UI_BACKEND'] = 'cegui'
    elif mode != 'newgame':
        raise ValueError(mode)
    settings_before = digest(install/'pal4.set')
    config_before = digest(install/'config.cfg')
    before = desktop()
    with (case/'stdout.log').open('wb') as stdout, (case/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen([str(install/'OpenPAL4-RmlUi.exe'), str(install/'config.cfg'), '--play'],
                                   cwd=install, env=environment, stdout=stdout, stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        (case/'pid.txt').write_text(str(process.pid), encoding='utf-8')
        try:
            code = process.wait(timeout=180 if mode in ('poetry-story', 'status') else 120)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            raise
    assert code == 0, f'{mode} failed; see {case}'
    normal = verify_normal_exit(install, case, modern=mode != 'legacy')
    assert normal['settings_persistent'] and (install/'pal4.set').is_file()
    loaded = json.loads((install/'runtime/settings-loaded.json').read_text(encoding='utf-8'))
    final = json.loads((install/'runtime/settings-before-exit.json').read_text(encoding='utf-8'))
    assert loaded['persistent'] and final['persistent']
    expected_audio = [0, 0] if expected_audio is None else expected_audio
    assert len(expected_audio) == 2 and all(abs(a-b) < 1e-6 for a,b in zip(loaded['audio'], expected_audio))
    text = (case/'stdout.log').read_text(encoding='utf-8', errors='replace')
    window_identity = dict(class_name=f'rwc_rebuilt_test_{process.pid}',
                           title=f'PAL4-Rebuilt-Test-{process.pid}')
    assert (f"Native automated window: class={window_identity['class_name']}; "
            f"title={window_identity['title']}") in text
    assert 'Native settings storage: player-install;' in text
    assert ('Native UI startup: backend=cegui; assets=legacy' if mode == 'legacy'
            else 'Native UI startup: backend=rmlui; assets=installed') in text
    gameplay = json.loads((install/'runtime/gameplay.json').read_text(encoding='utf-8')) if mode != 'title' else None
    if gameplay:
        assert gameplay['status'] == 'passed'
        if mode in ('read', 'write'):
            assert gameplay['scope'] == 'actual System preference and close'
            assert gameplay['read_only'] == (mode == 'read')
        elif mode in ('audio-read', 'audio-write'):
            assert gameplay['scope'] == 'actual System audio preference and close'
            assert gameplay['read_only'] == (mode == 'audio-read') and gameplay['live_miles_levels_verified']
            assert gameplay['before'] == gameplay['after'] == loaded['options'] == final['options']
            assert all(abs(a-b) < 1e-6 for a,b in zip(final['audio'], gameplay['audio_after'][:2]))
    else:
        assert normal['menu_exit_action'] and normal['menu_exit_actions'] == 1
    assert config_before == digest(install/'config.cfg')
    after = desktop()
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    from PIL import Image
    for raw in (install/'runtime').glob('*.rgba'):
        pixels = raw.read_bytes()
        metadata_path = Path(str(raw)+'.json')
        if metadata_path.exists():
            metadata = json.loads(metadata_path.read_text(encoding='utf-8'))
            assert (metadata['width'], metadata['height']) == frame_size
            assert (metadata['client_width'], metadata['client_height']) == frame_size
        else:
            assert frame_size == (800, 600), 'non-default dimensions require actual raster/client evidence'
        assert len(pixels) == frame_size[0]*frame_size[1]*4
        target = raw.with_suffix('.png')
        Image.frombytes('RGBA', frame_size, pixels).save(target)
        assert Image.open(target).convert('RGBA').tobytes() == pixels
        raw.unlink()
    receipt = dict(status='passed', mode=mode, frame_size=frame_size, loaded=loaded, before_exit=final,
                   automated_window_identity=window_identity,
                   gameplay=gameplay, normal_shutdown=normal, normal_shutdown_verified=True,
                   settings_before_sha256=settings_before, settings_after_sha256=digest(install/'pal4.set'),
                   executable_sha256=digest(install/'OpenPAL4-RmlUi.exe'), exit_code=code,
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input',
                                            before=before, after=after), all_ui_migrated=False)
    (case/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(mode, 'passed', flush=True)
    return receipt


def run(build, game_root, assets, output):
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError(output)
    sources = [game_root/'pal4.set', game_root/'config.cfg', game_root/'gamedata/ui.cpk',
               game_root/'save/7.dat', game_root/'save/7.png']
    hashes = {str(p): digest(p) for p in sources}
    output.mkdir(parents=True)
    run_game(build, game_root, assets, output/'baseline')
    baseline = output/'baseline/install'
    case = output/'settings-write'
    install = clone(baseline, case)
    for suffix in ('dat', 'png'):
        shutil.copyfile(game_root/f'save/7.{suffix}', install/f'save/0.{suffix}')
    write = launch(case, 'write')
    assert write['gameplay']['before'] == write['loaded']['options']
    assert write['gameplay']['verified_choices'] == 14
    for i, count in enumerate((3, 3, 2, 2)):
        assert write['gameplay']['after'][i] == (write['gameplay']['before'][i]+1) % count
    assert write['before_exit']['options'] == write['gameplay']['after']
    assert write['settings_before_sha256'] != write['settings_after_sha256']
    read_case = output/'settings-read'
    read_install = clone(install, read_case)
    for suffix in ('dat', 'png'):
        shutil.copyfile(install/f'save/0.{suffix}', read_install/f'save/0.{suffix}')
    read = launch(read_case, 'read')
    assert read['settings_before_sha256'] == write['settings_after_sha256']
    assert read['loaded']['options'] == write['gameplay']['after'] == read['gameplay']['before'] == read['gameplay']['after']
    assert read['loaded']['audio'] == write['before_exit']['audio'] == [0, 0]
    legacy_case = output/'legacy-read'
    legacy = clone(install, legacy_case)
    for name in ('CEGUIBase.dll', 'OIRAMLOOK.dll'):
        shutil.copyfile(game_root/name, legacy/name)
    legacy_result = launch(legacy_case, 'legacy')
    assert legacy_result['settings_before_sha256'] == write['settings_after_sha256']
    assert legacy_result['loaded']['options'] == write['gameplay']['after']
    quiz_case = output/'quiz-write'
    quiz_install = clone(baseline, quiz_case)
    quiz = launch(quiz_case, 'quiz')
    assert quiz['loaded']['quiz_flags'] == [0, 0, 0] and quiz['before_exit']['quiz_flags'] == [1, 1, 1]
    assert quiz['gameplay']['successful_categories'] == 3 and quiz['gameplay']['settings_saves'] == 3
    assert (quiz_install/'pal4.set').read_bytes() == (quiz_install/'runtime/quiz-persisted.set').read_bytes()
    clone(quiz_install, output/'quiz-read')
    quiz_read = launch(output/'quiz-read', 'title')
    assert quiz_read['settings_before_sha256'] == quiz['settings_after_sha256']
    assert quiz_read['loaded']['quiz_flags'] == [1, 1, 1]
    movie_case = output/'movie-write'
    movie_install = clone(baseline, movie_case)
    # Same v5 bit0 fixture as the existing original giMovie integration. Modify
    # only the private file, then require the actual script/movie service to save.
    locked = bytearray((movie_install/'pal4.set').read_bytes())
    assert struct.unpack_from('<I', locked)[0] == 5 and len(locked) >= 28
    struct.pack_into('<I', locked, 24, struct.unpack_from('<I', locked, 24)[0] & ~1)
    (movie_install/'pal4.set').write_bytes(locked)
    movie = launch(movie_case, 'newgame')
    assert not movie['loaded']['movie_flags'] & 1 and movie['before_exit']['movie_flags'] & 1
    clone(movie_install, output/'movie-read')
    movie_read = launch(output/'movie-read', 'title')
    assert movie_read['settings_before_sha256'] == movie['settings_after_sha256']
    assert movie_read['loaded']['movie_flags'] == movie['before_exit']['movie_flags']
    assert hashes == {str(p): digest(p) for p in sources}
    records = [output/name/'acceptance.json' for name in ('baseline', 'settings-write', 'settings-read', 'legacy-read', 'quiz-write', 'quiz-read', 'movie-write', 'movie-read')]
    receipt = dict(status='passed', actual_system_preference_cold_read=True, all_non_audio_choices_verified=True,
                   cross_backend_native_reader=True, quiz_completion_cold_read=True,
                   actual_movie_unlock_cold_read=True, restart_settings_not_normalized=True,
                   source_files_unchanged=True, source_hashes=hashes,
                   checks=[dict(receipt=str(p), sha256=digest(p)) for p in records],
                   executable_sha256=digest(baseline/'OpenPAL4-RmlUi.exe'),
                   all_ui_migrated=False, full_game_teardown=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
