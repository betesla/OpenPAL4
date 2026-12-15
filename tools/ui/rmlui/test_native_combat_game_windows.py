"""Natural encounter and actual Defend via the RmlUi Action view."""
import argparse
from test_native_game_windows import run
from native_capture import parse_size
if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        p.add_argument('--'+name, required=True)
    p.add_argument('--archive-slot', type=int, default=1)
    p.add_argument('--size', type=parse_size, default=(800, 600), help='Private game client dimensions; verified against capture metadata')
    p.add_argument('--round-trip', action='store_true', help='Continue through ordinary Flee commands and actual Scene return')
    p.add_argument('--attack', action='store_true', help='Attack, cancel and confirm a real target before Flee/Scene return')
    p.add_argument('--magic', action='store_true', help='Select an actual learned Magic through the modern page, cancel/reopen its target and verify original domain, MP cost and damage before Flee')
    p.add_argument('--property', action='store_true', help='Select an owned single-target recovery through the modern page and verify target cancel/reopen, original task, one-item consumption and actual HP recovery before Flee')
    p.add_argument('--stunt', action='store_true', help='Select an actually learned single-target steal, verify original SP cost and genuine pickup success/failure against inventory before Flee')
    p.add_argument('--defeat', action='store_true', help='Use only ordinary Defend until natural defeat, verify modern banner/original GameOver fade, menu and actual reload')
    p.add_argument('--victory', action='store_true', help='Use ordinary Attack/target commands to reach result1, verify modern Ending values/input, actual report rewards and Scene continuation')
    p.add_argument('--selectors', action='store_true', help='Exercise available original selectors with real rows, keyboard/context cancel and reopen before commands')
    a = p.parse_args()
    run(a.build, a.game_root, a.assets, a.output, archive_slot=a.archive_slot, combat_action=True, combat_roundtrip=a.round_trip or a.attack or a.magic or a.property or a.stunt, combat_attack=a.attack, combat_selectors=a.selectors, combat_magic=a.magic, combat_property=a.property, combat_stunt=a.stunt, combat_victory=a.victory, combat_defeat=a.defeat, viewport_size=a.size)
