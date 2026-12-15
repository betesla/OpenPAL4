"""Exercise original Quick Show/Close on the real RmlUi combat frame owner.

The explicit UI/mode fixture runs inside a normal encounter. It does not accept
quick-mode Start, results or rewards as playable.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
from test_native_game_windows import run as run_game


def run(build, game_root, assets, output, archive_slot=1):
    key = 'PAL4_NATIVE_QUICK_COMBAT_UI_PROBE'
    previous = os.environ.get(key)
    os.environ[key] = '1'
    try:
        run_game(build, game_root, assets, output, archive_slot=archive_slot,
                 combat_action=True, combat_roundtrip=True)
    finally:
        if previous is None:
            os.environ.pop(key, None)
        else:
            os.environ[key] = previous
    output = Path(output).resolve()
    marker = output/'install/runtime/quick-combat-ui-events.json'
    probe = json.loads(marker.read_text(encoding='utf-8'))
    scene_marker = output/'install/runtime/quick-unloaded-scene.json'
    scene = json.loads(scene_marker.read_text(encoding='utf-8'))
    assert scene['status'] == 'passed'
    for flag in ('actual_monster_constructor', 'null_child_events', 'ownership_guards', 'frame_lease_guards', 'cleanup'):
        assert scene[flag], flag
    assert not scene['world_loaded'] and scene['model_creations'] == 0
    assert not scene['actual_quick_combat']
    receipt = output/'acceptance.json'
    game = json.loads(receipt.read_text(encoding='utf-8'))
    assert game['status'] == probe['status'] == 'passed'
    assert game['exit_code'] == 0 and game['normal_shutdown_verified']
    assert game['actual_scene_return'] and game['resource_independence_proven']
    for flag in ('original_show_close', 'reopened', 'actual_rmlui_owner', 'normal_ui_restored', 'direct_ui_mode_fixture'):
        assert probe[flag], flag
    assert not probe['actual_quick_combat'] and not probe['framebuffer_verified']
    assert probe['startup_state'] == 7
    result = dict(status='passed', scope='original Quick UI events on actual RmlUi owner with normal encounter return',
                  component=probe, unloaded_scene=scene, executable_sha256=game['executable_sha256'],
                  scene_receipt=str(scene_marker), scene_receipt_sha256=hashlib.sha256(scene_marker.read_bytes()).hexdigest(),
                  game_receipt=str(receipt), game_receipt_sha256=hashlib.sha256(receipt.read_bytes()).hexdigest(),
                  component_receipt=str(marker), component_receipt_sha256=hashlib.sha256(marker.read_bytes()).hexdigest(),
                  desktop_observation=game['desktop_observation'], source_files_unchanged=game['source_settings_unchanged'],
                  actual_quick_combat=False, all_ui_migrated=False)
    (output/'quick-ui-acceptance.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--archive-slot', type=int, default=1)
    run(**vars(parser.parse_args()))
