"""Compare original timed hints with six modern views in a hidden private host."""
import argparse
import json
import os
from pathlib import Path
from test_native_game_windows import run

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    flag = 'PAL4_NATIVE_COMBAT_HINT_VIEW_PROBE'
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
    text = (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    marker = 'Native Combat hint views:'
    if marker not in text or 'SKIP:' in text:
        raise RuntimeError('Hint component did not finish; see stdout/stderr')
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    receipt = dict(status='passed', scope='six original hint geometries, clocks and value views',
                   actual_battle=False, host_receipt='acceptance.json',
                   executable_sha256=host['executable_sha256'],
                   component_result=next(line for line in text.splitlines() if marker in line))
    (output/'hints.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
