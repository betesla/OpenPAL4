"""Compare original combat selector controllers with their RmlUi value views.

Uses actual catalogs and a private inventory, with explicit learned/stat/condition
fixtures. Natural battle commands require the separate game-flow receipt.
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
    flag = 'PAL4_NATIVE_COMBAT_SELECTOR_PROBE'
    previous = os.environ.get(flag)
    os.environ[flag] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output, load=True, archive_slot=1, legacy_oracle='combat_selectors')
    finally:
        if previous is None:
            os.environ.pop(flag, None)
        else:
            os.environ[flag] = previous
    output = Path(args.output)
    text = (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    marker = 'Native Combat selector views:'
    if marker not in text or 'SKIP:' in text:
        raise RuntimeError('Selector component did not finish; see stdout/stderr')
    assert 'Native Combat selector source boundary: 25 DLL controls absent; 25 source rectangles compared' in text
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    receipt = dict(status='passed', legacy_oracle='combat_selectors', resource_independence_proven=False, scope='three combat selector value views and original DLL comparison',
                   actual_battle=False, learned_stat_condition_fixture=True, private_inventory=True,
                   legacy_layouts_absent=True, source_control_count=25, geometry_controls_compared=25,
                   ordinary_pointer=True, host_receipt='acceptance.json',
                   executable_sha256=host['executable_sha256'],
                   component_result=next(line for line in text.splitlines() if marker in line))
    (output/'selectors.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
