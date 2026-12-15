"""Original Ending elements against the modern value view in a hidden private host.

This component verifies geometry and synchronous mouse-down transport. It does
not create a battle outcome or grant rewards; use --victory for a real game flow.
"""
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
    flag = 'PAL4_NATIVE_COMBAT_ENDING_VIEW_PROBE'
    previous = os.environ.get(flag)
    os.environ[flag] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output, load=True, archive_slot=1, legacy_oracle='combat_ending')
    finally:
        if previous is None:
            os.environ.pop(flag, None)
        else:
            os.environ[flag] = previous
    output = Path(args.output)
    text = (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    marker = 'Native Combat Ending view:'
    if marker not in text or 'SKIP:' in text:
        raise RuntimeError('Ending component did not finish; see stdout/stderr')
    assert 'Native Combat Ending source boundary: 71 DLL controls absent; 71 source rectangles compared; money formatting preserved' in text
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    receipt = dict(status='passed', legacy_oracle='combat_ending', resource_independence_proven=False, scope='Ending original DLL geometry and value-view input',
                   actual_battle=False, ordinary_pointer=True, host_receipt='acceptance.json',
                   legacy_layout_absent=True, source_controls=71, geometry_controls=71,
                   money_formatting_preserved=True, duplicate_owner_preserved=True,
                   executable_sha256=host['executable_sha256'],
                   component_result=next(line for line in text.splitlines() if marker in line))
    (output/'ending.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
