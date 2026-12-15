"""Verify QuickAttack task execution on actual actors in a normal encounter.

This explicit task/mode fixture is a prerequisite check, not acceptance of the
player's quick-mode Start, scene, UI, result or rewards composition.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
from test_native_game_windows import run as run_game


def verify(output):
    output = Path(output).resolve()
    receipt = output/'acceptance.json'
    game = json.loads(receipt.read_text(encoding='utf-8'))
    marker = output/'install/runtime/quick-attack-parent.json'
    probe = json.loads(marker.read_text(encoding='utf-8'))
    assert game['status'] == probe['status'] == 'passed'
    assert game['exit_code'] == 0 and game['normal_shutdown_verified']
    assert game['actual_scene_return'] and game['post_return_scene_frames'] >= 30
    assert game['source_settings_unchanged'] and game['resource_independence_proven']
    assert game['prior_window_config']['width'] == 800 and game['prior_window_config']['height'] == 600
    assert probe['actual_actor_data'] and probe['direct_task_fixture'] and probe['mode_selection_fixture']
    assert probe['attacks'] == probe['initial_counter']+1 and probe['end_tasks'] == 1
    assert probe['gom_ticks'] > 0 and probe['ownership_retired']
    assert probe['target_hp_before'] > probe['target_hp_after'] >= 0
    assert not probe['actual_quick_combat'] and not probe['all_ui_migrated']
    result = dict(status='passed', scope='QuickAttack task component with actual actors/damage and normal Scene return',
                  component=probe, executable_sha256=game['executable_sha256'],
                  game_receipt=str(receipt), game_receipt_sha256=hashlib.sha256(receipt.read_bytes()).hexdigest(),
                  component_receipt=str(marker), component_receipt_sha256=hashlib.sha256(marker.read_bytes()).hexdigest(),
                  desktop_observation=game['desktop_observation'], source_files_unchanged=True,
                  actual_quick_combat=False, native_death_successor_verified=False, all_ui_migrated=False)
    target = output/'quick-parent-acceptance.json'
    if target.exists():
        raise FileExistsError(target)
    target.write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)
    return result


def run(build, game_root, assets, output, archive_slot=1):
    key = 'PAL4_NATIVE_QUICK_ATTACK_PARENT_PROBE'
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
    return verify(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--archive-slot', type=int, default=1)
    run(**vars(parser.parse_args()))
