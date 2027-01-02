"""Exercise the production Puzzle view in state8 using a bounded SDK script.

The script is a fixture, not a natural NPC/story entry. A fixed ordinary-input
walkthrough verifies layout0 success; Jigsaw mode remains separate.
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
    flag = 'PAL4_NATIVE_PUZZLE_WINDOW_VIEW_PROBE'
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
    marker = 'Native puzzle window view:'
    matches = [line for line in log.splitlines() if marker in line]
    if len(matches) != 1 or 'SKIP:' in log:
        raise RuntimeError('Puzzle state/view probe did not finish; see logs')
    for field in ('actual_state=8', 'SDK_fixture=1', 'DLL_root=0', 'cancel=1', 'gamepad_probe=1',
                  'timeout=1', 'delayed_close=1', 'reopen=1', 'released=1', 'actual_success=1',
                  'success_moves=17', 'mouse_release_moves=17', 'result_gate=1'):
        if field not in matches[0].split():
            raise RuntimeError('Missing puzzle evidence: ' + field)
    for name in ('puzzle-window', 'puzzle-reopened', 'puzzle-timeout', 'puzzle-success', 'puzzle-success-settled'):
        raw = output / 'install/runtime' / (name + '.rgba')
        pixels = raw.read_bytes()
        if len(pixels) != 800 * 600 * 4:
            raise RuntimeError('Unexpected puzzle frame dimensions')
        image = Image.frombytes('RGBA', (800, 600), pixels)
        if not image.convert('RGB').getbbox():
            raise RuntimeError('Empty puzzle frame')
        image.save(raw.with_suffix('.png'))
        if Image.open(raw.with_suffix('.png')).convert('RGBA').tobytes() != pixels:
            raise RuntimeError('Puzzle PNG conversion changed pixels')
        raw.unlink()
    host = json.loads((output / 'acceptance.json').read_text(encoding='utf-8'))
    receipt = dict(status='passed', actual_window=True, actual_minigame_state=True,
                   entry='bounded SDK script fixture after ordinary archive load',
                   actual_story_entry=False, actual_success=True, success_layout=0,
                   success_moves=17, mouse_release_selection=True, result_gate=True, jigsaw_mode=False,
                   scope='state8/simulated gamepad focus, slide, drop and cancel/timeout/ordinary layout0 success/delayed close/script resume/release',
                   result=matches[0], executable_sha256=host['executable_sha256'],
                   asset_manifest_sha256=host['asset_manifest_sha256'])
    (output / 'puzzle-window.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
