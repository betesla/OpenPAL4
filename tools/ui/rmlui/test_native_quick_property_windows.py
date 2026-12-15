"""Verify QuickUseProperty on actual actors, then normal battle/Scene return.

Mode, one inventory operand and injured HP/MP are explicit component fixtures.
This does not accept natural Quick Start, a full Quick battle or its rewards.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
from test_native_game_windows import run as run_game


def run(build, game_root, assets, output, archive_slot=1):
    key = 'PAL4_NATIVE_QUICK_PROPERTY_PROBE'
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
    marker = output/'install/runtime/quick-property-parent.json'
    receipt = output/'acceptance.json'
    probe = json.loads(marker.read_text(encoding='utf-8'))
    game = json.loads(receipt.read_text(encoding='utf-8'))
    assert game['status'] == probe['status'] == 'passed'
    assert game['exit_code'] == 0 and game['normal_shutdown_verified']
    assert game['actual_scene_return'] and game['post_return_scene_frames'] >= 30
    assert game['source_settings_unchanged'] and game['resource_independence_proven']
    assert game['prior_window_config']['width'] == 800 and game['prior_window_config']['height'] == 600
    assert probe['direct_mode_stock_stats_fixture'] and probe['cancel_preserved_stock']
    assert probe['stock_after'] == probe['stock_before']
    assert probe['hp_after'] > 1 or probe['mp_after'] > 1
    assert probe['gom_ticks'] > 0 and probe['parents'] == 2 and probe['ownership_retired']
    assert not probe['actual_quick_combat']
    result = dict(status='passed', scope='QuickUseProperty component on actual Player and normal battle/Scene return',
                  component=probe, executable_sha256=game['executable_sha256'],
                  game_receipt=str(receipt), game_receipt_sha256=hashlib.sha256(receipt.read_bytes()).hexdigest(),
                  component_receipt=str(marker), component_receipt_sha256=hashlib.sha256(marker.read_bytes()).hexdigest(),
                  source_files_unchanged=True, desktop_observation=game['desktop_observation'],
                  actual_quick_combat=False, death_successor_actor_tested=False, all_ui_migrated=False)
    target = output/'quick-property-acceptance.json'
    if target.exists():
        raise FileExistsError(target)
    target.write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result), flush=True)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--archive-slot', type=int, default=1)
    run(**vars(parser.parse_args()))
