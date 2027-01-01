"""Do not let diagnostic changes conceal a classic combat regression."""
from copy import deepcopy
import unittest

from compare_battle import classic_deaths


def samples():
    actors = [dict(actor=n, player=False, hp=0, facet_state=3) for n in (1, 2)]
    old = [dict(frame=i, actors=deepcopy(actors)) for i in range(120, 173)]
    pc = []
    for row in old:
        pc.append(deepcopy(row))
        if row["frame"] in (128, 169):
            n = 1 if row["frame"] == 128 else 2
            pc.append(dict(event="native_death", sequence=n, actor=n, player=0, accepted=1,
                           marker=0, markerAfter=0, stateBefore=3, stateAfter=3, hpBefore=0,
                           hpAfter=0, hpBasis=0, cap=0, written=0, notified=0, eventHp=0,
                           consumeSkill=0, ownedBefore=0, ownedAfter=0))
    mobile = deepcopy(pc)
    for row in mobile:
        if "frame" in row:
            row["frame"] *= 2
    return old, pc, mobile


class ClassicReceipts(unittest.TestCase):
    def test_mobile_timing_is_independent(self):
        classic_deaths(*samples())

    def test_pc_gameplay_change_rejected(self):
        ref, pc, avd = samples()
        pc[2]["actors"][0]["hp"] = 1
        with self.assertRaises(ValueError):
            classic_deaths(ref, pc, avd)

    def test_missing_duplicate_spurious_or_changed_receipt(self):
        for which in (1, 2):
            for mutation in ("missing", "duplicate", "hp", "notification", "state"):
                with self.subTest(which=which, mutation=mutation):
                    parts = samples()
                    rows = parts[which]
                    if mutation == "missing":
                        rows.pop(9)
                    if mutation == "duplicate":
                        rows.insert(9, rows[9])
                    if mutation == "hp":
                        rows[9]["hpAfter"] = 2
                    if mutation == "notification":
                        rows[9]["notified"] = 1
                    if mutation == "state":
                        rows[10]["actors"][0]["facet_state"] = 4
                    with self.assertRaises(ValueError):
                        classic_deaths(*parts)


if __name__ == "__main__":
    unittest.main()
