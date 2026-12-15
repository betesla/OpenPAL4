"""Verify the production Jigsaw page and original move-budget rules in state8.

Entry uses a controlled SDK script after ordinary archive loading. This is not
a natural story entry or proof of success for all twelve source layouts.
"""
import argparse
import json
import os
from pathlib import Path
from PIL import Image
from test_native_game_windows import run


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--' + name, required=True)
    args = parser.parse_args()
    flag = 'PAL4_NATIVE_JIGSAW_VIEW_PROBE'
    previous = os.environ.get(flag)
    os.environ[flag] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output, load=True, archive_slot=1)
    finally:
        if previous is None:
            os.environ.pop(flag, None)
        else:
            os.environ[flag] = previous
    output = Path(args.output)
    log = (output / 'stdout.log').read_text(encoding='utf-8', errors='replace')
    lines = [line for line in log.splitlines() if 'Native Jigsaw view:' in line]
    if len(lines) != 1 or 'SKIP:' in log:
        raise RuntimeError('Jigsaw view probe did not finish; see logs')
    for field in ('layouts=12', 'SDK_fixture=1', 'actual_state=8', 'DLL_root=0',
                  'source_move_budget=1', 'window_messages=1', 'pointer_close=6', 'success_moves=3',
                  'exhaustion_moves=3', 'actual_success=1', 'actual_failure=1',
                  'SDK_resume=1', 'inactive_retirement=1', 'ordinary_recreated=1', 'released=1'):
        if field not in lines[0].split():
            raise RuntimeError('Missing Jigsaw evidence: ' + field)
    for name in [f'jigsaw-layout-{i}' for i in range(12)] + ['jigsaw-success', 'jigsaw-exhausted', 'ordinary-after-jigsaw']:
        raw = output / 'install/runtime' / (name + '.rgba')
        pixels = raw.read_bytes()
        if len(pixels) != 800 * 600 * 4:
            raise RuntimeError('Unexpected Jigsaw frame dimensions')
        image = Image.frombytes('RGBA', (800, 600), pixels)
        if not image.convert('RGB').getbbox():
            raise RuntimeError('Empty Jigsaw frame')
        image.save(raw.with_suffix('.png'))
        if Image.open(raw.with_suffix('.png')).convert('RGBA').tobytes() != pixels:
            raise RuntimeError('Jigsaw PNG conversion changed pixels')
        raw.unlink()
    host = json.loads((output / 'acceptance.json').read_text(encoding='utf-8'))
    receipt = dict(status='passed', actual_window=True, actual_minigame_state=True,
                   jigsaw_mode=True, actual_story_entry=False, actual_success=True,
                   success_layouts=[0], failure_layouts=[0], navigation_layouts=list(range(12)),
                   inactive_owner_retired=True, ordinary_puzzle_recreated=True,
                   input_transport="Win32 window messages through production frame/menu routing",
                   entry='controlled SDK script after ordinary source archive load',
                   scope='12 layout/budget/text/navigation/close checks; layout0 success and move exhaustion',
                   result=lines[0], executable_sha256=host['executable_sha256'],
                   asset_manifest_sha256=host['asset_manifest_sha256'],
                   all_ui_migrated=False, full_game_teardown=False)
    (output / 'jigsaw.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
