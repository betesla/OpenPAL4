"""Exercise original QuickStunt using a real learned5507 and original resources.

Task/mode selection is explicit. SP, learned skills, target and inventory remain
real. This is not acceptance of the complete natural Quick battle.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
from test_native_game_windows import run as run_game


def run(build, game_root, assets, output, archive_slot=5):
    key = 'PAL4_NATIVE_QUICK_STUNT_PROBE'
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
    marker = output/'install/runtime/quick-stunt-parent.json'
    receipt = output/'acceptance.json'
    probe = json.loads(marker.read_text(encoding='utf-8'))
    game = json.loads(receipt.read_text(encoding='utf-8'))
    assert game['status'] == probe['status'] == 'passed'
    assert game['exit_code'] == 0 and game['normal_shutdown_verified']
    assert game['actual_scene_return'] and game['post_return_scene_frames'] >= 30
    assert game['source_settings_unchanged'] and game['resource_independence_proven']
    assert game['prior_window_config']['width'] == 800 and game['prior_window_config']['height'] == 600
    assert probe['direct_task_mode_fixture'] and probe['actual_learned_record'] == 5507
    assert probe['sp_after'] == probe['sp_before']-probe['cost']
    assert probe['successes']+probe['failures'] == 1
    assert probe['cold_cancel_preserved'] and probe['inventory_verified']
    assert probe['gom_ticks'] > 0 and probe['parents'] == 2 and probe['ownership_retired']
    assert not probe['actual_quick_combat']
    result = dict(status='passed', scope='QuickStunt component with actual learned skill/SP/inventory and normal Scene return',
                  component=probe, executable_sha256=game['executable_sha256'],
                  game_receipt=str(receipt), game_receipt_sha256=hashlib.sha256(receipt.read_bytes()).hexdigest(),
                  component_receipt=str(marker), component_receipt_sha256=hashlib.sha256(marker.read_bytes()).hexdigest(),
                  source_files_unchanged=True, desktop_observation=game['desktop_observation'],
                  actual_quick_combat=False, source_death_successor_actor_tested=False, all_ui_migrated=False)
    target = output/'quick-stunt-acceptance.json'
    if target.exists():
        raise FileExistsError(target)
    target.write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--archive-slot', type=int, default=5)
    run(**vars(parser.parse_args()))
