"""Verify the typed Role command with real four-role replacement services.

Uses the private hidden Load host; this is component evidence, not a natural
four-party battle acceptance. The component uses actual native pointer input.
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
    key = 'PAL4_NATIVE_ROLE_COMMAND_PROBE'
    prior = os.environ.get(key)
    os.environ[key] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output, load=True, archive_slot=1)
    finally:
        if prior is None:
            os.environ.pop(key, None)
        else:
            os.environ[key] = prior
    output = Path(args.output)
    log = (output/'stdout.log').read_text(encoding='utf-8', errors='replace')
    for marker in ('Native Player substitution57C6C0:', 'Native Player replacement:',
                   'Native Role substitution pointer:', 'Native Combat event output:'):
        if marker not in log:
            raise RuntimeError('Missing real service component result: '+marker)
    if 'SKIP:' in log:
        raise RuntimeError('A skipped probe is not acceptance')
    # Keep the host receipt intact. Only this dedicated receipt claims coverage
    # for the command; the ordinary Load receipt has its original narrow scope.
    host = json.loads((output/'acceptance.json').read_text(encoding='utf-8'))
    result = dict(status='passed', scope='typed Role substitution and real four-role replacement services',
                  actual_battle=False, ordinary_role_pointer=True,
                  event_output_component=True, natural_report_producer=False,
                  host_receipt='acceptance.json', executable_sha256=host['executable_sha256'])
    (output/'role-command.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result))
