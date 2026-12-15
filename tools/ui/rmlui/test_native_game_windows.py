"""Run the real native --play loop in a private, hidden RmlUi smoke install."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools/reconstruction'))
from prepare_pal4_comparison_game import configure_window
from pal4_settings_voice import enable_dialogue_voice
from deploy_runtime_assets import deploy
from native_exit_receipt import verify_normal_exit
from native_capture import parse_size, read_rgba


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def desktop():
    class Point(ctypes.Structure):
        _fields_ = [('x', ctypes.c_long), ('y', ctypes.c_long)]
    class LastInput(ctypes.Structure):
        _fields_ = [('size', ctypes.c_uint), ('time', ctypes.c_uint)]
    user = ctypes.WinDLL('user32', use_last_error=True)
    user.GetForegroundWindow.restype = ctypes.c_void_p
    position, last = Point(), LastInput(ctypes.sizeof(LastInput), 0)
    if not user.GetCursorPos(ctypes.byref(position)) or not user.GetLastInputInfo(ctypes.byref(last)):
        raise ctypes.WinError(ctypes.get_last_error())
    return dict(foreground=user.GetForegroundWindow(), cursor=[position.x, position.y], last_input=last.time)


def run(build, source, assets, output, legacy=False, about=False, tutorial=False, load=False, save=False, archive_directory=None, system=False, role=False, popup=False, equipment=False, magic=False, stunt=False, mission=False, smith=False, trade=False, archive_slot=0, inn=False, select_script=False, worldmap_script=False, hud=False, require_minimap_hover=False, require_scene_skill=False, require_team_cycle=False, combat_action=False, combat_roundtrip=False, combat_attack=False, combat_selectors=False, combat_magic=False, combat_property=False, combat_stunt=False, combat_victory=False, combat_defeat=False, scene_jump=False, pictures=False, movies=False, cast=False, quiz=False, quiz_tutorial=False, system_save=False, legacy_oracle=None, asset_override=False, combat_quick=False, viewport_size=(800, 600)):
    viewport_size = parse_size('x'.join(map(str, viewport_size)))
    width, height = viewport_size
    if (legacy or legacy_oracle is not None) and viewport_size != (800, 600):
        raise ValueError('Legacy oracle workflows require their original 800x600 fixture')
    # Internal oracle runners explicitly compare retired DLL controls. Ordinary
    # game workflows cannot opt out of the no-legacy-resource assertions.
    if legacy_oracle is not None:
        flags = {'combat_selectors': 'PAL4_NATIVE_COMBAT_SELECTOR_PROBE',
                 'combat_ending': 'PAL4_NATIVE_COMBAT_ENDING_VIEW_PROBE'}
        if (legacy_oracle not in flags or os.environ.get(flags[legacy_oracle]) != '1'
                or not load or any((legacy, about, tutorial, save, system, role, popup,
                equipment, magic, stunt, mission, smith, trade, inn, select_script,
                worldmap_script, hud, combat_action, scene_jump, pictures, movies, cast, quiz))):
            raise ValueError('Legacy oracle requires its explicit diagnostic flag and isolated load fixture')
    if system_save and (not system or hud):
        raise ValueError('--system-save requires independent --system mode')
    if quiz_tutorial and not quiz:
        raise ValueError('--quiz-tutorial requires --quiz')
    if quiz and any((legacy, about, tutorial, load, save, pictures, movies, cast, system, role, popup, equipment, magic, stunt, mission, smith, trade, inn, select_script, worldmap_script, hud, combat_action, combat_roundtrip, combat_attack, combat_selectors, combat_magic, combat_property, combat_stunt, combat_victory, combat_defeat, scene_jump)):
        raise ValueError('Quiz requires independent modern title workflow')
    if cast and any((legacy, about, tutorial, load, save, pictures, movies, system, role, popup, equipment, magic, stunt, mission, smith, trade, inn, select_script, worldmap_script, hud, combat_action, scene_jump)):
        raise ValueError('Cast requires independent modern title workflow')
    if movies and any((legacy, about, tutorial, load, save, pictures, system, role, popup, equipment, magic, stunt, mission, smith, trade, inn, select_script, worldmap_script, hud, combat_action, scene_jump)):
        raise ValueError('Movies require an independent modern title workflow')
    if pictures and any((legacy, about, tutorial, load, save, system, role, popup, equipment, magic, stunt, mission, smith, trade, inn, select_script, worldmap_script, hud, combat_action, combat_roundtrip, combat_attack, combat_selectors, combat_magic, combat_property, combat_stunt, combat_victory, combat_defeat, scene_jump)):
        raise ValueError('Pictures require their own modern title workflow')
    if scene_jump:
        if any((legacy,about,tutorial,load,save,system,role,popup,equipment,magic,stunt,mission,smith,trade,inn,select_script,worldmap_script,hud,combat_action)):
            raise ValueError('Jump requires its own modern archive workflow')
        load = True
    if combat_defeat and (not combat_action or any((combat_victory, combat_attack, combat_magic, combat_property, combat_stunt, combat_selectors, combat_roundtrip))):
        raise ValueError('Defeat requires its own Combat Action workflow without other command modes')
    if combat_victory and (not combat_action or combat_attack or combat_magic or combat_property or combat_stunt or combat_selectors):
        raise ValueError("Victory requires its own Combat Action workflow without other command/selector modes")
    if combat_stunt and (not (combat_action and combat_roundtrip) or combat_attack or combat_magic or combat_property):
        raise ValueError("Stunt requires its own Combat Action round-trip without an additional command mode")
    if combat_property and (not (combat_action and combat_roundtrip) or combat_attack or combat_magic):
        raise ValueError("Property requires its own Combat Action round-trip without an additional Attack or Magic")
    if combat_magic and (not (combat_action and combat_roundtrip) or combat_attack):
        raise ValueError("Magic requires its own Combat Action round-trip without an additional Attack")
    if combat_selectors and not (combat_action and combat_roundtrip):
        raise ValueError('Combat selector verification requires the Combat Action round-trip workflow')
    if combat_attack and not combat_roundtrip:
        raise ValueError('Attack target validation requires Combat return mode')
    if combat_roundtrip and not combat_action:
        raise ValueError('Combat return requires the Combat Action workflow')
    if combat_quick:
        if any((combat_roundtrip, combat_attack, combat_selectors, combat_magic, combat_property, combat_stunt, combat_victory, combat_defeat)):
            raise ValueError('Quick Combat requires its own automatic battle workflow')
        combat_action = True
    if combat_action:
        if any((legacy, about, tutorial, load, save, system, role, popup, equipment, magic, stunt, mission, smith, trade, inn, select_script, worldmap_script, hud, require_team_cycle, require_scene_skill, require_minimap_hover)):
            raise ValueError('Combat Action requires its own private archive flow')
        load = True
    if require_team_cycle and not hud:
        raise ValueError("--require-team-cycle requires --hud and an eligible source party")
    if require_scene_skill and not hud:
        raise ValueError("--require-scene-skill requires --hud and an eligible source archive")
    if require_minimap_hover and not hud:
        raise ValueError("--require-minimap-hover requires --hud and a populated source scene")
    if hud:
        if legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt or mission or smith or trade or inn or select_script or worldmap_script:
            raise ValueError('HUD requires its own private System workflow')
        system = True
    if worldmap_script and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt or mission or smith or trade or inn or select_script):
        raise ValueError("WorldMap SDK probe requires its own private archive flow")
    if select_script and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt or mission or smith or trade or inn):
        raise ValueError("Select SDK probe requires its own private archive flow")
    if inn and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt or mission or smith or trade):
        raise ValueError("Inn requires its own private archive flow")
    if trade and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt or mission or smith):
        raise ValueError("Trade requires its own private archive flow")
    if smith and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt or mission):
        raise ValueError("Smith requires its own private game flow")
    if mission and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic or stunt):
        raise ValueError("Mission requires its own private game flow")
    if stunt and (legacy or about or tutorial or load or save or system or role or popup or equipment or magic):
        raise ValueError("Stunt requires its own private game flow")
    if magic and (legacy or about or tutorial or load or save or system or role or popup or equipment):
        raise ValueError("Magic requires its own private game flow")
    if equipment and (legacy or about or tutorial or load or save or system or role or popup):
        raise ValueError("Equipment requires its own private game flow")
    if popup and (legacy or about or tutorial or load or save or system or role):
        raise ValueError("Popup requires its own private game flow")
    if role and (legacy or about or tutorial or load or save or system):
        raise ValueError("Role requires its own private game flow")
    if system and (legacy or about or tutorial or load or save):
        raise ValueError('The System main workflow requires its own RmlUi game flow')
    if save and (legacy or about or tutorial or load):
        raise ValueError('The Save workflow requires its own RmlUi game flow')
    if archive_directory and not (load or save or system or role or popup or equipment or magic or stunt or mission or smith or trade or inn or select_script or worldmap_script):
        raise ValueError('An archive directory requires Load, Save or System mode')
    load = load or save or system or role or popup or equipment or magic or stunt or mission or smith or trade or inn or select_script or worldmap_script
    if about and legacy:
        raise ValueError('The About workflow requires RmlUi')
    if tutorial and (legacy or about):
        raise ValueError('The tutorial workflow requires the RmlUi game flow')
    if load and (legacy or about or tutorial):
        raise ValueError('The Load workflow requires its own RmlUi game flow')
    build, source, assets, output = (Path(p).resolve() for p in (build, source, assets, output))
    if output.exists():
        raise FileExistsError('Use a new output directory; existing evidence is never replaced')
    executable = build / 'Release/pal4_renderware_application_entry_native_tests.exe'
    wrapper = build / 'Release/pal4_d3dx9_native.dll'
    # Modern game hosts read dynamic faces from the original UI package. The
    # generated font catalog belongs only to hosts without a source reader.
    for path in (executable, wrapper, source/'config.cfg', source/'pal4.set', assets/'manifest.json'):
        if not path.is_file():
            raise FileNotFoundError(path)
    output.mkdir(parents=True)
    if system:
        # A populated old list is required: an empty DLL list hides its scrollbar.
        oracle_exe = build/'Release/pal4_native_system_slider_oracle.exe'
        subprocess.run([str(oracle_exe), str(source), str(output/'oracle')], check=True,
                       timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
    install = output / 'install'
    install.mkdir()
    deployment = None
    if not legacy and not asset_override:
        deployment = deploy(assets, install/'ui/rmlui')
    for name in ('save', 'snapshoot', 'runtime', 'temp'):
        (install/name).mkdir()
    source_paths = {name: source/name for name in ('config.cfg', 'pal4.set')}
    archive_directory = Path(archive_directory).resolve() if archive_directory else source/'save'
    if load:
        for name in ('0.dat', '0.png'):
            source_file = archive_directory/f'{archive_slot}{Path(name).suffix}'
            source_paths['save/'+name] = source_file
            shutil.copy2(source_file, install/'save'/name)
    before = {name: digest(path) for name, path in source_paths.items()}
    legacy_ui_dlls = {'ceguibase.dll', 'oiramlook.dll'}
    for dll in source.glob('*.dll'):
        if not legacy and legacy_oracle is None and dll.name.lower() in legacy_ui_dlls:
            continue
        shutil.copy2(dll, install/dll.name)
    shutil.copy2(executable, install/'OpenPAL4-RmlUi.exe')
    shutil.copy2(wrapper, install/wrapper.name)
    config, prior = configure_window((source/'config.cfg').read_bytes(), modern=not legacy, size=viewport_size)
    (install/'config.cfg').write_bytes(config)
    settings = bytearray((source/'pal4.set').read_bytes())
    # Reuse the existing validated v5 settings boundary to locate the following
    # two audio floats. Preserve the actual voice flag; mute this private copy.
    _, voice = enable_dialogue_voice(settings)
    struct.pack_into('<ff', settings, voice['offset']+1, 0.0, 0.0)
    if combat_quick:
        # Actual serialized setting; game entry reads it normally. No mode,
        # actor, task, elapsed time or outcome is injected into the runtime.
        quick_offset = voice['offset']-20
        if struct.unpack_from('<I', settings, quick_offset)[0] not in (0, 1, 2):
            raise ValueError('Unexpected Quick option in private v5 settings')
        struct.pack_into('<I', settings, quick_offset, 1)
    if tutorial or quiz_tutorial:
        # GlobalDataSettings serializes five words before the voice byte;
        # tutorial enable is the third word (game settings offset +8).
        tutorial_offset = voice['offset']-20+8
        if struct.unpack_from('<I', settings, tutorial_offset)[0] not in (0, 1):
            raise ValueError('Unexpected tutorial option in private v5 settings')
        struct.pack_into('<I', settings, tutorial_offset, 1)
    (install/'pal4.set').write_bytes(settings)
    for name in ('gamedata', 'gamepatch', 'mss'):
        if (source/name).is_dir():
            os.symlink(source/name, install/name, target_is_directory=True)
    environment = {key: value for key, value in os.environ.items() if not key.startswith('PAL4_COMPARE_')}
    environment.update(PAL4_COMPARE_NONACTIVATING='1', PAL4_COMPARE_SCRIPTED_INPUT='1',
                       PAL4_COMPARE_FRAME_STEP_MS='17',
                       PAL4_RMLUI_SMOKE_DIR=str(install/'runtime'),
                       PAL4_NATIVE_CRASH_DUMP_DIR=str(output),
                       TEMP=str(install/'temp'), TMP=str(install/'temp'))
    environment.pop('PAL4_UI_BACKEND', None)
    environment.pop('PAL4_RMLUI_DATA', None)
    if legacy:
        environment['PAL4_UI_BACKEND'] = 'cegui'
    elif asset_override:
        environment['PAL4_RMLUI_DATA'] = str(assets)
    environment.pop('PAL4_RMLUI_SMOKE_SCENE_JUMP', None)
    if scene_jump:
        environment['PAL4_RMLUI_SMOKE_SCENE_JUMP'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_DEFEAT', None)
    if combat_defeat:
        environment['PAL4_RMLUI_SMOKE_COMBAT_DEFEAT'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_VICTORY', None)
    if combat_victory:
        environment['PAL4_RMLUI_SMOKE_COMBAT_VICTORY'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_STUNT', None)
    if combat_stunt:
        environment['PAL4_RMLUI_SMOKE_COMBAT_STUNT'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_PROPERTY', None)
    if combat_property:
        environment['PAL4_RMLUI_SMOKE_COMBAT_PROPERTY'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_MAGIC', None)
    if combat_magic:
        environment['PAL4_RMLUI_SMOKE_COMBAT_MAGIC'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_SELECTORS', None)
    if combat_selectors:
        environment['PAL4_RMLUI_SMOKE_COMBAT_SELECTORS'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_ATTACK', None)
    if combat_attack:
        environment['PAL4_RMLUI_SMOKE_COMBAT_ATTACK'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_RETURN', None)
    if combat_roundtrip:
        environment['PAL4_RMLUI_SMOKE_COMBAT_RETURN'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_COMBAT_ACTION', None)
    if combat_action:
        environment['PAL4_RMLUI_SMOKE_COMBAT_ACTION'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_ABOUT', None)
    environment.pop('PAL4_RMLUI_SMOKE_TUTORIAL', None)
    environment.pop('PAL4_RMLUI_SMOKE_LOAD', None)
    environment.pop('PAL4_RMLUI_SMOKE_SAVE', None)
    environment.pop('PAL4_RMLUI_SMOKE_SYSTEM_SAVE', None)
    if system_save:
        environment['PAL4_RMLUI_SMOKE_SYSTEM_SAVE'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_SYSTEM', None)
    # Prove default selection without the retired development opt-in.
    environment.pop('PAL4_RMLUI_HUD_VIEW', None)
    environment.pop('PAL4_RMLUI_SMOKE_HUD', None)
    environment.pop('PAL4_RMLUI_SMOKE_MINIMAP_HOVER', None)
    environment.pop('PAL4_RMLUI_SMOKE_SCENE_SKILL', None)
    environment.pop('PAL4_RMLUI_SMOKE_TEAM', None)
    if require_team_cycle:
        environment['PAL4_RMLUI_SMOKE_TEAM'] = '1'
    if require_scene_skill:
        environment['PAL4_RMLUI_SMOKE_SCENE_SKILL'] = '1'
    if require_minimap_hover:
        environment['PAL4_RMLUI_SMOKE_MINIMAP_HOVER'] = '1'
    if hud:
        environment['PAL4_RMLUI_SMOKE_HUD'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_ROLE', None)
    environment.pop('PAL4_RMLUI_SMOKE_POPUP', None)
    environment.pop('PAL4_RMLUI_SMOKE_EQUIPMENT', None)
    environment.pop('PAL4_RMLUI_SMOKE_MAGIC', None)
    environment.pop('PAL4_RMLUI_SMOKE_STUNT', None)
    environment.pop('PAL4_RMLUI_SMOKE_MISSION', None)
    environment.pop('PAL4_RMLUI_SMOKE_SMITH', None)
    environment.pop('PAL4_RMLUI_SMOKE_INN', None)
    environment.pop('PAL4_RMLUI_SMOKE_SELECT_SCRIPT', None)
    environment.pop('PAL4_RMLUI_SMOKE_WORLDMAP_SCRIPT', None)
    if worldmap_script:
        environment['PAL4_RMLUI_SMOKE_WORLDMAP_SCRIPT'] = '1'
    if select_script:
        environment['PAL4_RMLUI_SMOKE_SELECT_SCRIPT'] = '1'
    if inn:
        environment['PAL4_RMLUI_SMOKE_INN'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_TRADE', None)
    if trade:
        environment['PAL4_RMLUI_SMOKE_TRADE'] = '1'
    if smith:
        environment['PAL4_RMLUI_SMOKE_SMITH'] = '1'
    if mission:
        environment['PAL4_RMLUI_SMOKE_MISSION'] = '1'
    if stunt:
        environment['PAL4_RMLUI_SMOKE_STUNT'] = '1'
    if magic:
        environment['PAL4_RMLUI_SMOKE_MAGIC'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_QUIZ', None)
    if quiz:
        environment['PAL4_RMLUI_SMOKE_QUIZ'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_CAST', None)
    if cast:
        environment['PAL4_RMLUI_SMOKE_CAST'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_MOVIES', None)
    if movies:
        environment['PAL4_RMLUI_SMOKE_MOVIES'] = '1'
    environment.pop('PAL4_RMLUI_SMOKE_PICTURES', None)
    if pictures:
        environment['PAL4_RMLUI_SMOKE_PICTURES'] = '1'
    if about:
        environment['PAL4_RMLUI_SMOKE_ABOUT'] = '1'
    if tutorial:
        environment['PAL4_RMLUI_SMOKE_TUTORIAL'] = '1'
    if load:
        environment['PAL4_RMLUI_SMOKE_LOAD'] = '1'
    if save:
        environment['PAL4_RMLUI_SMOKE_SAVE'] = '1'
    if system:
        environment['PAL4_RMLUI_SMOKE_SYSTEM'] = '1'
    if role:
        environment['PAL4_RMLUI_SMOKE_ROLE'] = '1'
    if popup:
        environment['PAL4_RMLUI_SMOKE_POPUP'] = '1'
    if equipment:
        environment['PAL4_RMLUI_SMOKE_EQUIPMENT'] = '1'
    if combat_quick:
        environment['PAL4_RMLUI_SMOKE_COMBAT_QUICK'] = '1'
        environment['PAL4_RMLUI_SMOKE_COMBAT_VICTORY'] = '1'  # Read-only prize/progress observations.
    else:
        environment.pop('PAL4_RMLUI_SMOKE_COMBAT_QUICK', None)
    prior_desktop = desktop()
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen([str(install/'OpenPAL4-RmlUi.exe'), str(install/'config.cfg'), '--play'],
                                   cwd=install, env=environment, stdout=stdout, stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        (output/'pid.txt').write_text(str(process.pid))
        try:
            code = process.wait(timeout=120)
        except subprocess.TimeoutExpired:
            # Only this private test process is terminated; retain all evidence.
            process.kill()
            process.wait(timeout=15)
            raise RuntimeError(f'Native RmlUi smoke timed out; see {output}')
    if code:
        raise RuntimeError(f'Native RmlUi smoke exited {code}; see {output}/stderr.log')
    final_desktop = desktop()
    uninterrupted = prior_desktop['last_input'] == final_desktop['last_input']
    if uninterrupted and prior_desktop != final_desktop:
        raise RuntimeError('Native smoke changed desktop foreground/cursor without concurrent input')
    receipt_path = install/'runtime/gameplay.json'
    if not receipt_path.is_file():
        raise RuntimeError(f'Native RmlUi smoke exited normally before completing its workflow; see {output} logs and runtime progress')
    receipt = json.loads(receipt_path.read_text())
    receipt['normal_shutdown'] = verify_normal_exit(install, output, modern=not legacy)
    receipt['normal_shutdown_verified'] = True
    if combat_action:
        assert 'Native Combat Main boundary: 17 source DLL controls absent' in (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
        receipt['combat_main_legacy_layout_absent'] = True
        receipt['combat_main_source_control_count'] = 17
        assert 'Native Combat Action boundary: 7 source DLL controls absent' in (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
        receipt['combat_action_legacy_layout_absent'] = True
        receipt['combat_action_source_control_count'] = 7
        assert 'Native Combat selectors boundary: 25 source DLL controls absent' in (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
        receipt['combat_selectors_legacy_layouts_absent'] = True
        receipt['combat_selectors_source_control_count'] = 25
        assert 'Native Combat Role boundary: 71 source DLL controls absent' in (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
        receipt['combat_role_legacy_layout_absent'] = True
        receipt['combat_role_source_control_count'] = 71
        assert 'Native Combat Ending boundary: 71 source DLL controls absent' in (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
        receipt['combat_ending_legacy_layout_absent'] = True
        receipt['combat_ending_source_control_count'] = 71
    backend = 'cegui' if legacy else 'rmlui'
    if not legacy and not about and not pictures and not movies and not cast and not quiz:
        assert 'Native scene HUD presentation: rmlui default;' in (output/'stdout.log').read_text(encoding='utf-8', errors='replace'), 'Scene HUD did not select the default modern presentation'
        receipt['scene_hud_backend'] = 'rmlui'
        receipt['scene_hud_default_selected'] = True
    assert receipt['status'] == 'passed' and receipt['menu_backend'] == backend
    if quiz:
        if quiz_tutorial:
            assert receipt['tutorial_shown'] == 1 and receipt['tutorial_requests'] == 2
        assert receipt['quiz_backend'] == 'rmlui' and receipt['source_questions'] == 30 and receipt['answered_questions'] == 40
        assert receipt['successful_categories'] == 3 and receipt['failed_categories'] == 1 and receipt['settings_saves'] == 3 and receipt['success_sounds'] == 3
        written_settings = install/'runtime/quiz-persisted.set'
        assert struct.unpack_from('<4I', written_settings.read_bytes(), 0) == (5, 1, 1, 1)
        receipt['persisted_settings'] = str(written_settings.relative_to(output))
        receipt['persisted_settings_sha256'] = digest(written_settings)
        for field in ('ordinary_input', 'source_texts_and_order', 'source_answer_navigation', 'selection_does_not_confirm', 'pointer_cancel', 'failure_preserves_settings', 'real_result_modal', 'actual_settings_persisted', 'menu_return_and_reopen', 'documents_released', 'activities_restored'):
            assert receipt[field], field
    elif cast:
        assert receipt['cast_backend'] == 'rmlui' and receipt['source_records'] == 2
        for field in ('ordinary_keyboard_input', 'ordinary_pointer_input', 'original_texts', 'source_scroll_step', 'scroll_bounds', 'wheel_and_drag', 'drag_cancel', 'pointer_cancel', 'keyboard_navigation', 'layered_escape', 'menu_return_and_reopen', 'activities_restored', 'documents_released', 'closed_snapshot_no_reopen'):
            assert receipt[field], field
    elif movies:
        source_settings = (source/'pal4.set').read_bytes()
        assert struct.unpack_from('<I', source_settings, 0)[0] == 5
        assert receipt['source_unlock_mask'] == struct.unpack_from('<I', source_settings, 24)[0], 'Gameplay unexpectedly changed source movie unlock mask'
        assert receipt['movie_backend'] == 'rmlui' and receipt['unlocked_movies'] == receipt['eligible_source_movies'] > 0
        for field in ('ordinary_keyboard_input', 'ordinary_pointer_input', 'pointer_cancel', 'source_records', 'source_unlocks', 'pause_resume', 'restart', 'stop_return', 'natural_completion', 'logo_state_preserved', 'menu_return_and_reopen', 'documents_released', 'media_released'):
            assert receipt[field], field
    elif pictures:
        assert receipt['picture_backend'] == 'rmlui' and receipt['original_records'] == 10
        for field in ('ordinary_keyboard_input', 'ordinary_pointer_input', 'source_caption', 'pointer_cancel', 'source_image_files', 'source_navigation_bounds', 'source_image_centring', 'full_view_keyboard_navigation', 'pointer_keyboard_navigation', 'menu_return_and_reopen', 'documents_released'):
            assert receipt[field], field
    elif scene_jump:
        assert receipt['jump_progress_backend'] == 'rmlui' and receipt['actual_jump']
        assert receipt['normal_navigation'] and receipt['peak_height'] > receipt['start_position'][1] + 1
        for field in ('ordinary_keyboard_input','actual_preview','actual_flight','actual_landing','actual_player_movement','progress_document_released','preview_dummy_released','source_scene_preserved'):
            assert receipt[field], field
        assert receipt['post_jump_frames'] >= 30 and receipt['progress_on_release'] > 0
    elif combat_quick:
        for field in ('actual_quick_battle', 'actual_victory', 'actual_rewards', 'no_combat_world_or_models', 'ordinary_ending_input', 'actual_scene_return', 'documents_released', 'persistent_progress_verified'):
            assert receipt[field], field
        assert receipt['quick_frames'] > 0 and receipt['ending_value_checks'] > 0
        assert receipt['post_return_scene_frames'] >= 30
    elif combat_defeat:
        assert receipt['console_overlay_backend'] == 'rmlui' and receipt['game_over_backend'] == 'rmlui_live_caption'
        for field in ('ordinary_defend_input', 'defeat_overlay_rendered', 'actual_game_over', 'actual_logo_return', 'combat_documents_released', 'actor_rosters_cleared', 'overlay_batches_cleared', 'reload_cancel_confirm', 'actual_archive_restore', 'game_over_texture_view_released'):
            assert receipt[field], field
        assert receipt['game_over_live_text'] and receipt['retired_game_over_image_absent']
        assert receipt['game_over_caption_draws'] > 0
        assert receipt['actual_defend_tasks'] > 0 and receipt['game_over_draws'] >= 200
        energy = receipt['game_over_gpu_energy']
        assert energy[0] > energy[1] > energy[2] > 0
        assert receipt['post_logo_frames'] >= 90 and receipt['post_reload_scene_frames'] >= 30
        assert not receipt['all_battle_branches']
    elif combat_victory:
        assert receipt['ending_backend'] == 'rmlui' and receipt['actual_victory']
        assert receipt['victory_live_text'] and receipt['retired_victory_word_images_absent']
        for field in ('actual_rewards', 'actual_scene_return', 'ordinary_pointer', 'ending_down_before_release', 'legacy_ending_hidden', 'legacy_ending_input_absent', 'combat_documents_released'):
            assert receipt[field], field
        assert receipt['ending_value_checks'] > 0 and receipt['post_return_scene_frames'] >= 30
        assert receipt['level_up_count'] > 0 and receipt['persistent_progress_verified']
        for field in ('level_up_hint_visible', 'hint_documents_released', 'legacy_hint_layouts_absent'):
            assert receipt[field], field
        assert receipt['level_up_hint_backend'] == 'rmlui'
        receipt['ending_associated_hints_migrated'] = True
        assert receipt['console_overlay_backend'] == 'rmlui'
        for field in ('victory_overlay_rendered', 'ready_overlay_rendered', 'damage_numbers_rendered', 'overlay_batches_cleared'):
            assert receipt[field], field
        assert receipt['rank_overlay_expected'] == (receipt['original_score'] < 4)
        if receipt['rank_overlay_expected']:
            assert receipt['rank_overlay_rendered']
        receipt['rank_actual_game_verified'] = receipt['rank_overlay_expected'] and receipt['rank_overlay_rendered']
        receipt['ending_console_overlays_migrated'] = True
        # Actual battle rendering alone cannot prove the absence of DLL resource
        # queries. Combine this receipt with the same-binary overlay component.
        receipt['overlay_resource_metadata_retired'] = None
        assert receipt['complete_battle'] and not receipt['all_battle_branches']
    elif combat_action:
        assert receipt['action_backend'] == 'rmlui' and receipt['actual_defend_task']
        assert receipt['main_backend'] == 'rmlui' and receipt['legacy_main_hidden']
        assert receipt['ordinary_pointer'] and receipt['cancel_preserved'] and receipt['legacy_action_hidden']
        assert receipt['defend_tasks'] > 0 and not receipt['complete_battle']
        if combat_roundtrip:
            assert receipt['actual_flee_task'] and receipt['actual_scene_return']
            assert receipt['action_document_released'] and receipt['actor_scene_restored']
            assert receipt['main_document_released'] and receipt['legacy_role_hidden_after_return']
            assert receipt['role_backend'] == 'rmlui' and receipt['role_values_verified']
            assert receipt['role_document_released'] and receipt['legacy_role_hidden']
            assert receipt['role_stat_refresh_verified'] and receipt['role_value_checks'] > 1
            assert receipt['role_output_toggle'] and receipt['role_output_document_released']
            if combat_selectors:
                assert receipt['combat_selector_navigation']
                assert receipt['combat_selector_opened_mask'] & 2
                assert not (receipt['combat_selector_opened_mask'] & receipt['combat_selector_skipped_mask'])
            assert receipt['flee_tasks'] > 0 and receipt['post_return_scene_frames'] >= 30
        if combat_attack:
            assert receipt['actual_player_attack'] and receipt['target_cancelled'] and receipt['target_confirmed']
            assert receipt['main_hover_verified']
            assert receipt['actual_attack_damage'] and receipt['target_hp_after'] < receipt['target_hp_before']
        if combat_magic:
            magic_receipt = json.loads((install/'runtime/combat-magic.json').read_text())
            assert magic_receipt['status'] == 'passed' and magic_receipt['selector_backend'] == 'rmlui'
            for field in ('ordinary_pointer', 'row_cancel_preserved', 'target_cancel_preserved', 'selector_reopened', 'actual_magic_domain'):
                assert magic_receipt[field], field
            assert magic_receipt['cast_hint_backend'] == 'rmlui' and magic_receipt['cast_hint_visible']
            assert magic_receipt['legacy_hint_layouts_absent']
            assert magic_receipt['source_db_cost'] > 0
            assert magic_receipt['mp_before'] - magic_receipt['mp_after'] == magic_receipt['source_db_cost']
            assert magic_receipt['casts_after'] == magic_receipt['casts_before'] + 1
            assert magic_receipt['hp_after'] < magic_receipt['hp_before']
            receipt['magic_command'] = magic_receipt
        if combat_property:
            property_receipt = json.loads((install/'runtime/combat-property.json').read_text())
            assert property_receipt['status'] == 'passed' and property_receipt['selector_backend'] == 'rmlui'
            for field in ('ordinary_pointer', 'row_cancel_preserved', 'target_cancel_preserved', 'selector_reopened', 'actual_property_domain', 'unrelated_inventory_preserved'):
                assert property_receipt[field], field
            assert property_receipt['stock_before'] - property_receipt['stock_after'] == 1
            assert property_receipt['hp_after'] > property_receipt['hp_before'] > 0
            receipt['property_command'] = property_receipt
        if combat_stunt:
            stunt_receipt = json.loads((install/'runtime/combat-stunt.json').read_text())
            assert stunt_receipt['status'] == 'passed' and stunt_receipt['selector_backend'] == 'rmlui'
            for field in ('ordinary_pointer', 'row_cancel_preserved', 'target_cancel_preserved', 'selector_reopened', 'actual_stunt_domain', 'pickup_inventory_verified'):
                assert stunt_receipt[field], field
            assert stunt_receipt['source_sp_cost'] > 0
            assert stunt_receipt['sp_before'] - stunt_receipt['sp_after'] == stunt_receipt['source_sp_cost']
            assert stunt_receipt['casts_after'] == stunt_receipt['casts_before'] + 1
            assert stunt_receipt['steal_succeeded'] or stunt_receipt['pickup_failures'] > 0
            receipt['stunt_command'] = stunt_receipt
    elif about:
        assert receipt['about_backend'] == 'rmlui' and receipt['original_records'] == 16
        assert receipt['ordinary_keyboard_input'] and receipt['menu_return_and_reopen']
    elif worldmap_script:
        assert receipt['worldmap_backend'] == 'rmlui' and receipt['synthetic_entry']
        assert not receipt['original_npc_interaction']
        for field in ('legacy_layout_absent', 'actual_sdk_initializer', 'actual_destination_loading', 'ordinary_input', 'state11', 'same_context_wait', 'temporary_xml_retired', 'actor_frozen', 'pointer_cancel', 'confirmation_cancel', 'original_flight_timer', 'document_release', 'inventory_unchanged'):
            assert receipt[field], field
        assert (receipt['source_world'], receipt['source_area'], receipt['source_story']) == ('M11', '1', 70700)
        assert (receipt['world'], receipt['area'], receipt['story']) == ('M11', '1', 70700)
        assert receipt['flight_frames'] >= 60 and receipt['legs'] == 2
        assert receipt['actual_scene_round_trip'] and receipt['cached_controller_reused'] and receipt['destination_scripts_retired']
        assert receipt['destination_loading_frames'] > 0 and receipt['post_action_scene_frames'] >= 30
    elif select_script:
        assert receipt['select_backend'] == 'rmlui' and receipt['synthetic_script']
        assert not receipt['original_npc_interaction']
        assert receipt['script_results'] == [1, 0, 2, 1]
        for field in ('legacy_layout_absent', 'legacy_dynamic_controls_absent', 'ordinary_input', 'modal_state10', 'same_context_wait', 'temporary_xml_retired', 'modal_actor_frozen', 'cancelled_continuation', 'pointer_cancel', 'document_release', 'inventory_unchanged', 'source_story_unchanged'):
            assert receipt[field], field
        assert receipt['post_action_scene_frames'] >= 30
    elif inn:
        assert receipt['inn_backend'] == 'rmlui'
        for field in ('legacy_layout_absent', 'ordinary_input', 'source_geometry_component_verified', 'bounded_actor_positioning', 'original_npc_interaction', 'modal_state10', 'cancel_preserves_inventory', 'settle_pointer_cancel', 'payment_confirmation_cancel', 'actual_room_service', 'original_script_wait', 'document_release'):
            assert receipt[field], field
        assert not receipt['natural_npc_flow']
        assert receipt['money_before']-receipt['money_after'] == receipt['cost'] == 300
        assert receipt['story'] == 50400 and receipt['area'] == 'Q04CY'
        assert receipt['night_dialogue_presentations'] >= 5 and receipt['post_action_scene_frames'] >= 30
    elif trade:
        assert receipt['trade_backend'] == 'rmlui'
        for field in ('selector_legacy_layout_absent', 'ordinary_input', 'source_geometry', 'actual_sale', 'cancel_preserves_inventory', 'selector_pointer_cancel', 'legacy_layout_absent', 'quantity_and_total', 'document_release', 'reopen', 'game_state_return', 'original_npc_interaction', 'bounded_actor_positioning', 'original_npc_restored', 'player_and_hud_restored', 'script_wait_verified'):
            assert receipt[field], field
        assert receipt['count_before']-receipt['count_after'] == 1
        assert receipt['money_after']-receipt['money_before'] == receipt['source_unit_proceeds'] > 0
        assert receipt['post_action_scene_frames'] >= 30
        assert not receipt['natural_npc_flow']
        assert receipt['original_task_no_yes']
        task = json.loads((install/'runtime/trade-task-results.json').read_text())
        assert task['status'] == 'passed' and task['quest_backend'] == 'rmlui'
        assert (task['global_before'], task['global_after_no'], task['global_after_yes']) == (0, 0, 1)
        assert (task['no_result'], task['yes_result']) == (0, 1)
        assert task['started_after']-task['started_before'] == task['finished_after']-task['finished_before'] == 2
        for field in ('cancel_preserves_scripts', 'inventory_unchanged', 'parent_waits_for_child', 'modal_state10', 'original_npc_player_hud_restored', 'mouse_no_keyboard_yes'):
            assert task[field], field
        receipt['task_results'] = task
    elif smith:
        assert receipt['smith_backend'] == 'rmlui'
        for field in ('ordinary_input', 'source_geometry', 'actual_rows_and_details', 'legacy_layout_absent', 'cancelled_release_navigation', 'three_modes', 'selection_modes_cancel', 'cancel_preserves_inventory', 'actual_foundry_craft', 'source_material_costs', 'preview_and_effect', 'document_release', 'reopen'):
            assert receipt[field], field
        assert receipt['opened_from_system'] and receipt['money_cost'] == 0 and receipt['post_action_scene_frames'] >= 30
        costs = json.loads((install/'runtime/smith-craft-costs.json').read_text())
        assert costs['money_before']-costs['money_after'] == receipt['money_cost']
        assert costs['items'] and all(item['before']-item['after'] == item['cost'] for item in costs['items'])
        receipt['craft_costs'] = costs
        assert receipt['actual_strengthening'] and receipt['actual_enchantment'] and receipt['depleted_potential_preserves_state']
        receipt['upgrades'] = [json.loads((install/f'runtime/smith-upgrade-effect-{mode}.json').read_text()) for mode in (1, 2)]
        for upgrade in receipt['upgrades']:
            assert upgrade['all_other_instances_unchanged']
            assert upgrade['money_before'] == upgrade['money_after']
            assert upgrade['materials'] and all(item['before']-item['after'] == item['cost'] for item in upgrade['materials'])


    elif mission:
        assert receipt['mission_backend'] == 'rmlui'
        for field in ('source_geometry', 'actual_task_and_chapter_rows', 'actual_task_details', 'legacy_hidden', 'legacy_layout_absent', 'cancel_release_keyboard', 'ordinary_tab_release_tracking', 'chapter_keyboard_scroll', 'chapter_mouse_sync', 'tab_cancel_and_shortcuts', 'story_preserved', 'layered_escape_and_reopen', 'document_release'):
            assert receipt[field], field
        assert receipt['post_action_scene_frames'] >= 30
    elif stunt:
        assert receipt['stunt_backend'] == 'rmlui'
        assert receipt['late_insufficient_rage'] and receipt['disabled_after_exhaustion']
        assert receipt['actual_cast_count'] == 10 and receipt['keyboard_cast_count'] == 1
        assert receipt['rage_before'] == 100 and receipt['rage_after'] == 0
        assert len(receipt['consumed_items']) == 2
        for item in receipt['consumed_items']:
            assert item['before']-item['after'] == item['cost_per_cast']*receipt['actual_cast_count']
        for field in ('ordinary_input', 'cancel_preserves_game_data', 'actual_stunt_effect', 'original_rage_cost', 'original_inventory_cost', 'document_release'):
            assert receipt[field], field
        assert receipt['post_action_scene_frames'] >= 30
    elif magic:
        assert receipt['magic_backend'] == 'rmlui'
        assert receipt['actual_learn'] and receipt['actual_healing']
        assert receipt['cast_key'] == 5001 and receipt['cast_cost'] == 25
        assert receipt['hp_after'] > receipt['hp_before']
        for field in ('all_categories', 'source_geometry', 'actual_rows_and_details', 'legacy_hidden', 'legacy_layout_absent', 'cancel_release_keyboard', 'category_release_tracking', 'player_arrows', 'cancel_preserves_game_data', 'stunt_mouse_keyboard_popup', 'four_role_cycle', 'source_stunt_relative_geometry', 'document_release'):
            assert receipt[field], field
        assert receipt['post_action_scene_frames'] >= 30
    elif equipment:
        assert receipt['equipment_backend'] == 'rmlui'
        for field in ('all_categories', 'source_geometry', 'actual_rows_and_details', 'legacy_hidden', 'legacy_layout_absent', 'category_release_tracking', 'cancel_release_keyboard', 'player_arrows', 'preview_preserves_live_stats', 'cancel_preserves_game_data', 'actual_equip', 'actual_unequip', 'original_equipment_restored', 'stats_84_words_restored', 'actual_discard', 'document_release'):
            assert receipt[field], field
        assert receipt['post_action_scene_frames'] >= 30
    elif popup:
        assert receipt['popup_backend'] == 'rmlui' and receipt['property_body_backend'] == 'rmlui'
        for field in ('property_owner_retirement', 'property_document_release', 'property_legacy_layout_absent', 'property_category_release_tracking', 'property_cancel_release_keyboard', 'property_legacy_hidden', 'property_source_geometry', 'property_actual_rows', 'property_actual_details', 'property_all_categories', 'property_keyboard_scroll', 'property_row_cancel', 'property_layered_escape_reopen'):
            assert receipt[field], field
        for field in ('role_selector_legacy_layout_absent', 'role_selector_release_tracking', 'role_selector_geometry', 'role_selector_actual_stats', 'role_selector_legacy_hidden', 'role_cancel_preserves_stats', 'actual_mouse_keyboard_item_use', 'actual_recovery'):
            assert receipt[field], field
        assert receipt['role_selector_backend'] == 'rmlui' and receipt['used_item_count'] == 2
        assert receipt['stack_before_use'] - receipt['stack_after_use'] == 2
        assert receipt['mouse_hp_after'] > receipt['mouse_hp_before'] or receipt['mouse_mp_after'] > receipt['mouse_mp_before']
        assert receipt['popup_source_geometry'] and receipt['popup_legacy_hidden'] and receipt['popup_legacy_layout_absent']
        assert receipt['cancel_preserves_inventory'] and receipt['actual_discard'] and receipt['list_refreshed']
        assert receipt['post_action_scene_frames'] >= 30
    elif role:
        for field in ('role_actual_stats', 'role_source_geometry', 'role_live_levels', 'role_legacy_hidden', 'role_legacy_layout_absent', 'role_cancel_selection', 'role_mouse_party_swap', 'role_keyboard_party_swap', 'role_reopen_order'):
            assert receipt[field], field
        assert receipt['role_backend'] == 'rmlui' and receipt['post_role_scene_frames'] >= 30
    elif system:
        assert receipt['hud_legacy_layouts_absent']
        assert receipt['system_legacy_layout_absent']
        assert receipt['system_main_backend'] == 'rmlui' and receipt['ordinary_keyboard_and_mouse']
        assert receipt['pointer_cancel_preserved']
        assert receipt['system_overlay_backend'] == 'rmlui' and receipt['overlay_geometry_match']
        assert receipt['decoration_legacy_layouts_absent'] and receipt['toolbar_legacy_layout_absent'] and receipt['toolbar_pointer_release_navigation']
        assert receipt['overlay_legacy_hidden'] and receipt['overlay_actual_help_close'] and receipt['overlay_actual_toolbar_system']
        assert receipt['embedded_load_actual_restore'] and receipt['embedded_list_geometry_observed'] and receipt['embedded_page_row_cancel']
        oracle = json.loads((output/'oracle/system-list.json').read_text())
        observed = json.loads((install/'runtime/system-list-geometry.json').read_text())
        assert oracle['status'] == 'passed' and oracle['backend'] == 'cegui-dll' and oracle['rows'] == 10
        for field in ('area', 'page_size', 'row_height'):
            actual, expected = observed[field], oracle[field]
            pairs = zip(actual, expected, strict=True) if isinstance(actual, list) else [(actual, expected)]
            assert all(abs(a-b) <= .02 for a, b in pairs), (field, actual, expected)
        receipt['embedded_list_geometry_match'] = True
        receipt['list_oracle_receipt'] = 'oracle/system-list.json'
        assert receipt['ten_option_callbacks'] and receipt['bgm_track_callback'] and receipt['keyboard_audio_steps']
        assert receipt['actual_miles_stream_volume'] and receipt['sfx_drag_cancel'] and receipt['options_close_reopen']
        assert receipt['original_options_geometry_match'] and receipt['populated_statistics'] == 12
        assert receipt['original_button_geometry_match'] and receipt['legacy_main_hidden']
        assert receipt['options_return'] and receipt['load_return'] and receipt['quit_cancel'] and receipt['close_reopen']
        assert receipt['options_backend'] == 'rmlui' and receipt['embedded_storage_backend'] == 'rmlui' and receipt['post_system_scene_frames'] >= 30
        if system_save:
            saved = json.loads((install/'runtime/system-save.json').read_text(encoding='utf-8'))
            assert saved['status'] == 'passed' and saved['save_count'] == 1 and saved['saved_slot'] == 0
            for field in ('ordinary_keyboard_input', 'source_save_permitted', 'legacy_layout_absent', 'cancel_preserves_files', 'cancel_close_reopen_confirm', 'actual_embedded_save', 'actual_thumbnail_write', 'selected_row_refreshed', 'documents_released'):
                assert saved[field], field
            assert saved['post_save_scene_frames'] >= 30
            receipt['embedded_save'] = saved
    elif save:
        assert receipt['save_backend'] == receipt['load_backend'] == receipt['loading_backend'] == 'rmlui'
        assert receipt['ordinary_keyboard_input'] and receipt['cancel_close_reopen_confirm']
        assert receipt['cancel_preserves_files'] and receipt['actual_game_save'] and receipt['actual_thumbnail_write']
        assert receipt['save_count'] == 1 and receipt['saved_slot'] == 0 and receipt['post_save_scene_frames'] >= 30
    elif load:
        assert receipt['load_backend'] == receipt['loading_backend'] == 'rmlui'
        assert receipt['ordinary_keyboard_input'] and receipt['cancel_reopen_confirm']
        assert receipt['actual_archive_restore'] and receipt['player_scene_and_animation_bound']
        assert receipt['loaded_slot'] == 0 and receipt['loaded_scene_frames'] >= 30
        assert receipt['story'] == receipt['expected_header_story'] and receipt['loading_frames'] > 0
        assert receipt['movie_escape_inputs'] == 0
    else:
        assert receipt['loading_backend'] == receipt['dialogue_backend'] == backend
        if tutorial:
            assert receipt['world'] == 'Q01' and receipt['story'] >= 10201
            assert receipt['tutorial_backend'] == 'rmlui' and receipt['original_tutorial_key'] == 10
            assert receipt['tutorial_wait_retired'] and receipt['ordinary_tutorial_confirm']
            assert receipt['tutorial_closed_frame'] > receipt['tutorial_shown_frame']
        else:
            assert (receipt['world'], receipt['area'], receipt['story']) == ('Q01', 'N01', 10100)
        assert receipt['dialogue_frames'] >= 30 and receipt['loading_frames'] > 0 and receipt['fade_draws'] > 0
    if not legacy and not about and not load and not pictures and not movies and not cast and not quiz:
        assert receipt['original_script_next_dialogue'] and receipt['confirm_inputs'] > 0
        first = json.loads((install/'runtime/first-dialogue-model.json').read_text(encoding='utf-8'))
        following = json.loads((install/'runtime/next-dialogue-model.json').read_text(encoding='utf-8'))
        assert first['configured'] and first['typing']['finished']
        assert first['shown'] == first['characters'] > first['display_text'].index('：') + 1
        assert following['id'] > first['id'] and following['shown'] > 0
    logs = list((install/'temp').glob('pal4-rmlui-native-*.log'))
    assert len(logs) == (0 if legacy else 1)
    diagnostics = [line for path in logs for line in path.read_text().splitlines() if line.startswith(('0:', '1:', '2:', '3:'))]
    if diagnostics:
        raise RuntimeError(f'RmlUi diagnostics: {diagnostics}')
    assert before == {name: digest(path) for name, path in source_paths.items()}
    from PIL import Image
    raw_capture = install/('runtime/quiz-question.rgba' if quiz else 'runtime/cast-credits.rgba' if cast else 'runtime/movie-preview.rgba' if movies else 'runtime/picture-preview.rgba' if pictures else 'runtime/about.rgba' if about else 'runtime/load-list.rgba' if load else 'runtime/first-dialogue.rgba')
    pixels = read_rgba(raw_capture, viewport_size)
    assert len(pixels) == width*height*4
    capture = raw_capture.with_suffix('.png')
    Image.frombytes('RGBA', viewport_size, pixels).save(capture)
    assert Image.open(capture).convert('RGBA').tobytes() == pixels
    raw_capture.unlink()
    if not legacy:
        following_capture = install/('runtime/quiz-menu-return.rgba' if quiz else 'runtime/cast-menu-return.rgba' if cast else 'runtime/movie-menu-return.rgba' if movies else 'runtime/picture-menu-return.rgba' if pictures else 'runtime/about-menu-return.rgba' if about else 'runtime/loaded-scene.rgba' if load else 'runtime/next-dialogue.rgba')
        following_pixels = read_rgba(following_capture, viewport_size)
        assert len(following_pixels) == width*height*4
        following_png = following_capture.with_suffix('.png')
        Image.frombytes('RGBA', viewport_size, following_pixels).save(following_png)
        assert Image.open(following_png).convert('RGBA').tobytes() == following_pixels
        following_capture.unlink()
    if pictures or movies or cast or quiz:
        for name in ((('quiz-tutorial',) if quiz_tutorial else ()) + ('quiz-failure', 'quiz-success-1', 'quiz-success-2', 'quiz-success-3') if quiz else ('cast-scrolled', 'cast-websites', 'cast-panel-closed') if cast else ('movie-play', 'movie-paused', 'movie-completed') if movies else ('picture-first', 'picture-last')):
            raw = install / 'runtime' / (name + '.rgba')
            pixels_extra = read_rgba(raw, viewport_size)
            assert len(pixels_extra) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels_extra).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels_extra
            raw.unlink()
    if load:
        raw = install/'runtime/load-confirm.rgba'
        data = read_rgba(raw, viewport_size)
        assert len(data) == width*height*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', viewport_size, data).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == data
        raw.unlink()
    if combat_action and not (combat_victory or combat_defeat):
        for name in ('combat-event-output', 'combat-event-output-drag') + (('combat-action', 'combat-defend', 'combat-flee', 'combat-return') if combat_roundtrip else ('combat-action', 'combat-defend')) + (('combat-target', 'combat-main-hover', 'combat-attack', 'combat-attack-hit') if combat_attack else ()):
            raw = install/('runtime/'+name+'.rgba')
            data = read_rgba(raw, viewport_size)
            assert len(data) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, data).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == data
            raw.unlink()
    if scene_jump:
        for name in ('scene-jump-preview','scene-jump-flight','scene-jump-landed'):
            raw = install/('runtime/'+name+'.rgba')
            pixels = read_rgba(raw, viewport_size)
            assert len(pixels) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    if combat_defeat:
        for name in ('combat-defeat-initial', 'combat-defeat-banner', 'combat-game-over', 'combat-defeat-menu', 'combat-defeat-reloaded'):
            raw = install/('runtime/'+name+'.rgba')
            pixels = read_rgba(raw, viewport_size)
            assert len(pixels) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            if name == 'combat-defeat-menu':
                assert Image.open(png).convert('RGB').getbbox(), 'Returned menu framebuffer is empty'
            raw.unlink()
    if combat_victory:
        for name in ('combat-ending-initial', 'combat-ending-values', 'combat-ending-hidden', 'combat-victory-return', 'combat-level-up-hint'):
            raw = install/('runtime/'+name+'.rgba')
            pixels = read_rgba(raw, viewport_size)
            assert len(pixels) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    if combat_magic:
        raw = install/'runtime/combat-cast-hint.rgba'
        pixels = read_rgba(raw, viewport_size)
        assert len(pixels) == width*height*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', viewport_size, pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    for enabled, prefix in ((combat_property, 'property'), (combat_magic, 'magic'), (combat_stunt, 'stunt')):
        if not enabled:
            continue
        for raw in (install/'runtime').glob(f'combat-{prefix}-*.rgba'):
            pixels = read_rgba(raw, viewport_size)
            assert len(pixels) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    if combat_selectors:
        for raw in (install/'runtime').glob('combat-selector-*.rgba'):
            pixels = read_rgba(raw, viewport_size)
            assert len(pixels) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    if hud:
        hud_receipt = json.loads((install/'runtime/hud-pointer.json').read_text())
        assert hud_receipt['status'] == 'passed' and hud_receipt['actual_run_cycles'] == 3
        for field in ('ordinary_window_input', 'mode_restored', 'pointer_cancel', 'original_press_release_flags', 'legacy_portrait_hidden_detached', 'unrelated_game_state_preserved'):
            assert hud_receipt[field], field
        assert receipt['hud_system_pointer']
        receipt['hud_pointer'] = hud_receipt
        minimap_receipt = json.loads((install/'runtime/minimap-pointer.json').read_text())
        assert minimap_receipt['status'] == 'passed'
        for field in ('ordinary_window_input', 'original_toggle', 'renderer_visibility', 'pointer_cancel', 'original_gesture_order', 'legacy_hidden_detached', 'original_geometry', 'restored'):
            assert minimap_receipt[field], field
        assert minimap_receipt['marker_validated'] or minimap_receipt['marker_source_unavailable']
        assert not minimap_receipt['full_minimap_migration']
        receipt['minimap_pointer'] = minimap_receipt
        minimap_load = json.loads((install/'runtime/minimap-after-load.json').read_text())
        assert minimap_load['status'] == 'passed'
        for field in ('same_owner', 'modal_document_release', 'modal_reopen', 'actual_load_restore', 'legacy_hidden_detached', 'renderer_visibility'):
            assert minimap_load[field], field
        receipt['minimap_after_load'] = minimap_load
        if require_team_cycle:
            for name in ('scene-team', 'scene-team-after-load'):
                result = json.loads((install/'runtime'/f'{name}.json').read_text())
                if result.get('status') != 'passed':
                    raise RuntimeError(f'Actual team cycle failed: {name}')
                receipt[name.replace('-', '_')] = result
        if require_scene_skill:
            for name in ('scene-skill', 'scene-skill-after-load'):
                result = json.loads((install/'runtime'/f'{name}.json').read_text())
                if result.get('status') != 'passed':
                    raise RuntimeError(f'Actual scene skill failed: {name}')
                receipt[name.replace('-', '_')] = result
        if require_minimap_hover:
            hover = json.loads((install/'runtime/minimap-hover.json').read_text())
            assert hover['status'] == 'passed'
            for field in ('ordinary_window_input', 'actual_icon_lookup', 'actual_gob_map_info', 'actual_game_string', 'source_layout', 'blank_closes', 'four_second_game_timer', 'reopen'):
                assert hover[field], field
            receipt['minimap_hover'] = hover
            hover_load = json.loads((install/'runtime/minimap-hover-after-load.json').read_text())
            assert hover_load['status'] == 'passed' and hover_load['modal_closed'] and hover_load['actual_load_retired']
            receipt['minimap_hover_after_load'] = hover_load
            help_receipt = json.loads((install/'runtime/hud-help.json').read_text())
            assert help_receipt['status'] == 'passed'
            for field in ('ordinary_window_input', 'original_help_rules', 'real_database', 'real_settings_save', 'real_modal_frame', 'temporary_xml_released', 'actor_control_frozen', 'layered_escape', 'pointer_cancel', 'close_reopen', 'cached_owner_no_reseed', 'source_game_state_preserved'):
                assert help_receipt[field], field
            assert help_receipt['post_help_scene_frames'] == 30
            receipt['hud_help'] = help_receipt
            after_load = json.loads((install/'runtime/hud-help-after-load.json').read_text())
            assert after_load['status'] == 'passed'
            for field in ('actual_archive_load', 'same_help_owner', 'no_reseed', 'seen_flags_preserved', 'real_modal_frame', 'temporary_xml_released', 'document_released', 'hud_restored'):
                assert after_load[field], field
            receipt['hud_help_after_load'] = after_load
    if system:
        for name in ((tuple(f'scene-team-{i}' for i in range(1, receipt['scene_team']['switches']+1)) if require_team_cycle else ()) + (('scene-skill-active', 'scene-skill-insufficient', 'scene-skill-retired') if require_scene_skill else ()) + (('minimap-hover', 'minimap-hover-reopened') if require_minimap_hover else ()) + (('minimap-scene', 'minimap-toggled', 'minimap-restored', 'minimap-marker', 'hud-scene', 'hud-after-run', 'hud-system-entry', 'hud-system-return', 'hud-help-topics', 'hud-help-content', 'hud-help-return', 'hud-help-reopened', 'hud-help-after-load') if hud else ()) + ('system-main', 'system-options', 'system-options-changed', 'system-options-reopened', 'system-quit-confirm', 'system-load', 'system-load-confirm', 'system-actual-loading', 'system-main-return', 'system-main-reopened', 'after-system')):
            raw = install/f'runtime/{name}.rgba'
            data = read_rgba(raw, viewport_size)
            assert len(data) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, data).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == data
            raw.unlink()
    if system_save:
        captures = list((install/'runtime').glob('system-save-*.rgba'))
        assert len(captures) == 5
        for raw in captures:
            data = read_rgba(raw, viewport_size)
            assert len(data) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, data).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == data
            raw.unlink()
    if role or popup or equipment or magic or stunt or mission or smith or trade or inn or select_script or worldmap_script:
        for raw in (install/'runtime').glob('*worldmap-sdk*.rgba' if worldmap_script else '*select-sdk*.rgba' if select_script else '*inn*.rgba' if inn else '*trade*.rgba' if trade else '*smith*.rgba' if smith else '*mission*.rgba' if mission else '*stunt*.rgba' if stunt else '*magic*.rgba' if magic else '*role*.rgba' if role else '*equipment*.rgba' if equipment else '*property*.rgba'):
            pixels = read_rgba(raw, viewport_size)
            assert len(pixels) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    if save:
        for name in ('before-save', 'save-list', 'save-confirm', 'save-refreshed', 'after-save'):
            raw = install/f'runtime/{name}.rgba'
            data = read_rgba(raw, viewport_size)
            assert len(data) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, data).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == data
            raw.unlink()
    if save or system_save:
        with Image.open(install/'save/0.png') as thumbnail:
            thumbnail.load()
            assert thumbnail.width > 0 and thumbnail.height > 0
        receipt['written_archive_sha256'] = {name: digest(install/'save'/name) for name in ('0.dat', '0.png')}
        receipt['written_archive_bytes'] = (install/'save/0.dat').stat().st_size
        receipt['archive_input_directory'] = str(archive_directory)
        run(build, source, assets, output/'reload', load=True, archive_directory=install/'save', asset_override=asset_override)
        restored = json.loads((output/'reload/acceptance.json').read_text())
        assert restored['actual_archive_restore'] and restored['player_scene_and_animation_bound']
        assert (restored['world'], restored['area'], restored['story']) == (receipt['world'], receipt['area'], receipt['story'])
        assert receipt['written_archive_sha256'] == {name: digest(install/'save'/name) for name in ('0.dat', '0.png')}
        receipt['saved_archive_reloaded'] = True
        receipt['reload_receipt'] = 'reload/acceptance.json'
    if tutorial:
        for name in ('tutorial', 'after-tutorial'):
            raw = install/f'runtime/{name}.rgba'
            data = read_rgba(raw, viewport_size)
            assert len(data) == width*height*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', viewport_size, data).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == data
            raw.unlink()
        receipt['private_tutorial_option'] = 1
    if load:
        receipt['archive_input_slot'] = archive_slot
    assert b'Native game heap capability: MORECORE trim unsupported; mmap release retained' in (output/'stdout.log').read_bytes()
    receipt['morecore_auto_trim_supported'] = False
    expected_startup = 'cegui; assets=legacy' if legacy else 'rmlui; assets=override' if asset_override else 'rmlui; assets=installed'
    assert 'Native UI startup: backend='+expected_startup in (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    receipt['ui_startup'] = dict(backend='cegui' if legacy else 'rmlui',
                                 selection='explicit_legacy' if legacy else 'asset_override' if asset_override else 'player_default',
                                 asset_environment_present='PAL4_RMLUI_DATA' in environment,
                                 backend_environment_present='PAL4_UI_BACKEND' in environment,
                                 installed_asset_directory=str(install/'ui/rmlui') if deployment else None,
                                 deployed_files=len(deployment['members']) if deployment else 0)
    receipt['legacy_ui_dlls_staged'] = sorted(p.name for p in install.glob('*.dll') if p.name.lower() in legacy_ui_dlls)
    if legacy or legacy_oracle is not None:
        assert len(receipt['legacy_ui_dlls_staged']) == 2
    else:
        assert not receipt['legacy_ui_dlls_staged']
    if legacy:
        assert b'Native legacy UI feedback: actual WindowManager sink installed' in (output/'stdout.log').read_bytes()
    if not legacy:
        source_resources = json.loads((install/'runtime/ui-source-resources.json').read_text(encoding='utf-8'))
        assert source_resources['source_resources_ready'] and source_resources['ui_root_ready']
        for key in ('legacy_default_sound_sink', 'legacy_sound_player_owned'):
            assert not source_resources[key], key
        assert source_resources['legacy_sound_player_slot'] == 0
        assert not source_resources['legacy_main_present'] and not source_resources['legacy_save_present']
        if legacy_oracle is None:
            for key in ('legacy_system_present','legacy_renderer_present','legacy_provider_address','legacy_module_loaded'):
                assert not source_resources[key], key
            assert source_resources['legacy_system_slot'] == 0
            assert not source_resources['legacy_desktop_present'] and not source_resources['legacy_gui_sheet_present']
            assert not source_resources['legacy_package_assets_bound'], 'Modern game flow bound legacy resource/texture adapters'
            for key in ('legacy_default_font', 'widget_dll_loaded'):
                assert not source_resources[key], key
            for key in ('legacy_resource_loads', 'legacy_texture_loads', 'legacy_glyph_creates'):
                assert source_resources[key] == 0, key
        else:
            assert source_resources['legacy_system_present'] and source_resources['legacy_renderer_present'] and source_resources['legacy_provider_address'] and source_resources['legacy_module_loaded']
            assert source_resources['legacy_desktop_present'] and source_resources['legacy_gui_sheet_present']
            assert source_resources['legacy_package_assets_bound'] and source_resources['legacy_resource_loads'] > 0
        receipt['legacy_oracle'] = legacy_oracle
        receipt['resource_independence_proven'] = legacy_oracle is None
        receipt['source_resources'] = source_resources
        feedback = json.loads((install/'runtime/ui-control-feedback.json').read_text(encoding='utf-8'))
        assert feedback['actual_playback_service'] and len(feedback['requests']) == 3
        assert all(type(count) is int and count >= 0 for count in feedback['requests'])
        assert sum(feedback['requests']) > 0, 'No ordinary control feedback reached the game audio service'
        assert 0 < feedback['started_handles'] + feedback['gated_requests'] <= sum(feedback['requests'])
        assert not feedback['audible_output_proven'] and not feedback['all_ui_migrated']
        receipt['control_feedback'] = feedback
    receipt.update(source_settings_unchanged=True, viewport_size=list(viewport_size), fixed_step_ms=17, private_audio_levels=[0, 0],
                   rmlui_diagnostics_clean=True, asset_directory=str(assets), asset_manifest_sha256=digest(assets/'manifest.json'), executable_sha256=digest(install/'OpenPAL4-RmlUi.exe'),
                   source_hashes=before, prior_window_config=prior, exit_code=code)
    receipt['quiz_capture' if quiz else 'cast_capture' if cast else 'movie_capture' if movies else 'picture_capture' if pictures else 'about_capture' if about else 'load_list_capture' if load else 'first_dialogue_capture'] = str(capture.relative_to(output))
    receipt['framebuffer_rgba_sha256'] = hashlib.sha256(pixels).hexdigest()
    receipt['desktop_observation'] = dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input',
                                          before=prior_desktop, after=final_desktop)
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', required=True)
    parser.add_argument('--game-root', required=True)
    parser.add_argument('--assets', required=True)
    parser.add_argument('--output', required=True)
    parser.add_argument('--size', type=parse_size, default=(800, 600), help='Private client dimensions; actual framebuffer and client metadata must match')
    parser.add_argument('--legacy', action='store_true', help='Explicitly select the CEGUI diagnostic presentation')
    parser.add_argument('--asset-override', action='store_true', help='Test the developer resource override instead of default installed assets')
    parser.add_argument('--quiz-tutorial', action='store_true', help='With --quiz, explicitly enable the tutorial option in the private settings and require tutorial 11 to open once')
    parser.add_argument('--quiz', action='store_true', help='Actual title quiz, source questions/grading, failure and three successful settings saves')
    parser.add_argument('--cast', action='store_true', help='Actual title Cast credits/site text, scrolling, navigation and layered return/reopen')
    parser.add_argument('--movies', action='store_true', help='Actual title movie preview/play, source unlocks, pause/restart/stop and natural completion')
    parser.add_argument('--pictures', action='store_true', help='Visit all original title picture records, full images, cancellation, return and reopen')
    parser.add_argument('--about', action='store_true', help='Visit all original About records through the actual native menu and return/reopen')
    parser.add_argument('--tutorial', action='store_true', help='Enable tutorials in the private settings copy and continue the original opening through tutorial 10')
    parser.add_argument('--load', action='store_true', help='Copy slot0 privately and restore it through ordinary title/Load/confirmation input')
    parser.add_argument('--save', action='store_true', help='Restore a save-point archive, save through ordinary Space/Save input, then cold reload the written archive')
    parser.add_argument('--worldmap-script', action='store_true', help='Synthetic SDK map entry with real worldMap.csb init, flight and destination loading')
    parser.add_argument('--select-script', action='store_true', help='Synthetic SDK SelectDialog through actual game ModalFrame loop')
    parser.add_argument('--inn', action='store_true', help='Restore ChenZhou50300; bounded entrance/innkeeper placement, original Inn cancellation/payment/night script')
    parser.add_argument('--trade', action='store_true', help='Restore Q02 privately; bounded actor placement beside NPC4021, ordinary Space, original Trade sale and script/Scene return')
    parser.add_argument('--smith', action='store_true', help='Restore privately and validate actual Smith foundry crafting')
    parser.add_argument('--mission', action='store_true', help='Restore privately and validate actual Mission tasks/chapters/details and selection synchronization')
    parser.add_argument('--stunt', action='store_true', help='Restore privately and validate legitimate learned Stunt costs/effects through RmlUi')
    parser.add_argument('--magic', action='store_true', help='Restore privately and validate original Magic categories/data/lifecycle through RmlUi')
    parser.add_argument('--equipment', action='store_true', help='Restore privately and validate actual Equipment equip/unequip/restore/discard through RmlUi')
    parser.add_argument('--popup', action='store_true', help='Restore privately and validate actual Property discard through the RmlUi popup')
    parser.add_argument('--role', action='store_true', help='Restore privately and exercise actual RmlUi Role state and party swaps')
    parser.add_argument('--require-team-cycle', action='store_true', help='With --hud, require ordinary Tab through the actual party, owner/position/skin updates and Load restore')
    parser.add_argument('--require-scene-skill', action='store_true', help='With --hud, require actual skill pointer/key debit, insufficient hint, timed retirement and Load restoration')
    parser.add_argument('--require-minimap-hover', action='store_true', help='With --hud, require actual MapInfo/GameString hover and four-second clock evidence; may position the private actor near a real active source marker')
    parser.add_argument('--jump', action='store_true', help='Restore an original jump-area archive, use ordinary held/released Space and verify actual preview/flight/landing')
    parser.add_argument('--hud', action='store_true', help='Selected production RmlUi HUD Run/cancel/System round trip, followed by real System/Load workflow')
    parser.add_argument('--system-save', action='store_true', help='With --system and a source scene permitting Save, cancel/confirm a real embedded save and cold reload it')
    parser.add_argument('--system', action='store_true', help='Restore privately and exercise the RmlUi System main with existing child-page services')
    parser.add_argument('--archive-slot', type=int, default=0, help='Read-only source slot copied as private slot0')
    parser.add_argument('--archive-directory', help='Read-only directory containing 0.dat and 0.png; defaults to GAME_ROOT/save')
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output, args.legacy, args.about, args.tutorial, args.load, args.save, args.archive_directory, args.system, args.role, args.popup, args.equipment, args.magic, args.stunt, args.mission, args.smith, args.trade, args.archive_slot, args.inn, args.select_script, args.worldmap_script, args.hud, args.require_minimap_hover, args.require_scene_skill, args.require_team_cycle, scene_jump=args.jump, pictures=args.pictures, movies=args.movies, cast=args.cast, quiz=args.quiz, quiz_tutorial=args.quiz_tutorial, system_save=args.system_save, asset_override=args.asset_override, viewport_size=args.size)
