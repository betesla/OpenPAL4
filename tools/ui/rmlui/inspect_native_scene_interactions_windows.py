"""Read loaded original GOB/EVF state after ordinary private archive loading.

This is an interaction inventory, not proof of a story trigger or UI migration.
"""
import argparse
import json
import os
from pathlib import Path

from test_native_game_windows import run


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--' + name, required=True)
    parser.add_argument('--archive-slot', type=int, required=True)
    args = parser.parse_args()
    flag = 'PAL4_NATIVE_SCENE_INTERACTION_SNAPSHOT'
    previous = os.environ.get(flag)
    os.environ[flag] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output,
            load=True, archive_slot=args.archive_slot)
    finally:
        if previous is None:
            os.environ.pop(flag, None)
        else:
            os.environ[flag] = previous
    output = Path(args.output)
    snapshot_path = output / 'install/runtime/source-interactions.json'
    snapshot = json.loads(snapshot_path.read_text(encoding='utf-8'))
    receipt = json.loads((output / 'acceptance.json').read_text(encoding='utf-8'))
    for key in ('world', 'area', 'story'):
        if snapshot[key] != receipt[key]:
            raise RuntimeError('Interaction inventory differs from loaded archive: ' + key)
    if snapshot['actual_story_entry'] or snapshot['all_ui_migrated']:
        raise RuntimeError('Read-only inventory overclaims story/migration acceptance')
    print(json.dumps(dict(snapshot=str(snapshot_path), world=snapshot['world'],
                          area=snapshot['area'], story=snapshot['story'],
                          objects=len(snapshot['objects']), events=len(snapshot['events']),
                          actual_story_entry=False)))
