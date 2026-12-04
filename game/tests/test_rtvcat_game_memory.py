"""Verify actual public SDK calls allocate and free arrays in their creating domain."""
import argparse
import json
import subprocess
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', required=True)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    result = subprocess.run([args.executable, str(args.output)], check=True, capture_output=True, text=True)
    print(result.stdout.strip())
    trace = json.loads(args.output.read_text(encoding='utf8'))
    assert trace['enabled'] and trace['recent']['dropped'] == 0
    records = trace['recent']['records']
    sdk = [r for r in records if (r.get('source') or '').endswith('rtvcat_game_memory_native.cpp')]
    assert sdk, 'actual SDK C++ temporary imports still resolve outside the game heap'
    alive = {}
    requests = []
    for row in sdk:
        if row['kind'] == 0:
            assert row['after'] and row['after'] not in alive
            alive[row['after']] = row
            requests.append(row['size'])
        else:
            assert row['kind'] == 1 and row['before'] in alive, 'SDK free did not use its creating domain'
            birth = alive.pop(row['before'])
            assert birth['usable_after'] == row['usable_before']
    assert not alive and requests.count(48) >= 2, 'both real two-triangle adjacency arrays must be observed and freed'
    print(f'PASS: {len(requests)} SDK C++ allocations with matching game frees; request48 adjacency arrays={requests.count(48)}')


if __name__ == '__main__':
    main()
