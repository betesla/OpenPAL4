"""Run a real setting1 Quick encounter in a hidden private installation.

The private serialized setting selects mode normally. No actor/task/mode,
clock, combat outcome or reward is injected into the running game.
"""
import argparse
from test_native_game_windows import run

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    parser.add_argument('--archive-slot', type=int, default=5)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output,
        archive_slot=args.archive_slot, combat_quick=True)
