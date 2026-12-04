"""Validate real engine-owned allocations while respecting the late SDK owner."""
import argparse
import json
import subprocess
from pathlib import Path


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', required=True)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    result = subprocess.run([args.executable, str(args.output)], capture_output=True, text=True)
    print(result.stdout.strip())
    if result.stderr:
        print(result.stderr.strip())
    result.check_returncode()
    document = json.loads(args.output.read_text(encoding='utf8'))
    trace = document['trace']
    assert trace['enabled'] and trace['recent']['dropped'] == 0
    events = [r for r in trace['recent']['records'] if (r.get('source') or '').endswith('native_angelscript_game_memory.cpp')]
    assert events, 'engine allocation imports still use the host allocator'
    live = {}
    for row in events:
        if row['kind'] == 0:
            assert row['after'] and row['after'] not in live
            live[row['after']] = row
        else:
            assert row['kind'] == 1 and row['before'] in live
            birth = live.pop(row['before'])
            assert birth['usable_after'] == row['usable_before']
    assert any(r['size'] == 42 for r in live.values()), 'actual late37-byte BSTR retained until registered shutdown free'
    assert sum(r['usable_after'] for r in live.values()) == document['retained_game_bytes'], 'all remaining bytes belong to retained SDK process owners'
    assert 'PASS: late SDK free after observer teardown' in result.stdout
    assert 'PASS: SDK global owners and late string fully release the game heap' in result.stdout
    print(f'PASS: {len(events)} engine allocation/free observations, {len(live)} retained SDK owners fully release at process shutdown')
