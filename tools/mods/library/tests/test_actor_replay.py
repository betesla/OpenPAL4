"""Offline evidence checks. Never count these as player runs."""
import unittest
from types import SimpleNamespace

from actor_replay import MOTION, PEAR, TRIPO, validate_log


class ActorEvidence(unittest.TestCase):
    def evidence(self, owner, links, speed=1):
        context = SimpleNamespace(model="107", motion=True, owner=owner, record={})
        lines = ["save loaded slot=11 scene=M01/1 leader=2",
                 "locomotion mounted owner=" + MOTION,
                 f"locomotion pose slot=2 clip=2 speed={speed} floor=3 visual=1 treads=0"]
        for n in links:
            lines.append(f"locomotion bound slot=2 model=107 joints=160 links={n}")
        validate_log(context, "\n".join(lines), True)
        return context.record["motion"]

    def test_missing_or_intermittent_links(self):
        for counts in ([0], [], [0, 44], [44, 0]):
            with self.subTest(counts=counts), self.assertRaisesRegex(RuntimeError, "attachment"):
                self.evidence(PEAR, counts)

    def test_same_rig_different_meshes(self):
        for body in (TRIPO, PEAR):
            self.assertEqual(self.evidence(body, [44])["links"], 44)
        self.assertEqual(self.evidence(None, [0])["links"], 0)
        with self.assertRaisesRegex(RuntimeError, "attachment"):
            self.evidence(None, [44])

    def test_no_motion(self):
        with self.assertRaisesRegex(RuntimeError, "movement"):
            self.evidence(PEAR, [44], speed=0)


if __name__ == "__main__":
    unittest.main()
