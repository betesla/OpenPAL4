import json
from pathlib import Path
import tempfile
import unittest

from check_quick_retries import compare, summarize


class QuickRetryTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.save = self.root / "5.dat"
        self.save.write_bytes(b"fixture")

    def run_log(self, seed, result, *, hp=0, enemy=2503, manual=False):
        path = self.root / str(seed)
        path.mkdir()
        (path / "runtime.log").write_text("field encounter monster=m02-05-03 world=M02 story=20200\n")
        party = [dict(actor=i, record_id=n, player=i == 1, hp=100, mp=10, rage=0,
                      turn_count=0, facet_state=1, equipment_definitions=[])
                 for i, n in enumerate([1, enemy], 1)]
        turn = dict(observation="battle", system_phase=2, system_result=0, control_started=manual,
                    injected=None, actors=party, combat_seed=seed)
        last = ["game_over", "scene_return", "scene_return_incomplete"][result]
        rows = [turn, dict(turn, actors=[dict(party[0], hp=hp), party[1]]),
                dict(event="end_sequence", result=result),
                dict(observation=last, application_state_id=7 if result == 0 else 1)]
        (path / "combat-inputs.jsonl").write_text("".join(json.dumps(r)+"\n" for r in rows))
        return path

    def test_terminal_result_not_initial_result_or_exit_code(self):
        runs = [(self.save, self.run_log(i, i, hp=i)) for i in range(3)]
        receipt = compare(runs)
        self.assertEqual(receipt["distinct_seeds"], 3)
        self.assertEqual([row["result"] for row in receipt["runs"]], ["defeat", "victory", "escape"])

    def test_rejects_different_inputs(self):
        first = self.run_log(1, 0)
        other = self.root / "6.dat"
        other.write_bytes(b"different")
        for second in [(other, first), (self.save, self.run_log(2, 0, enemy=2504))]:
            with self.assertRaisesRegex(ValueError, "different save"):
                compare([(self.save, first), second])

    def test_reserve_and_hp_loss_are_not_inferred_from_ai_choice(self):
        logs = self.run_log(1, 0)
        with (logs / "runtime.log").open("a") as stream:
            stream.write("Combat AI action 3 doCureAction\n")
        trace = logs / "combat-inputs.jsonl"
        start, wipe, end, terminal = map(json.loads, trace.read_text().splitlines())
        reserve = dict(start["actors"][0], actor=3, record_id=1002, facet_state=0)
        start["actors"].append(reserve)
        wipe["actors"].append(reserve)
        active = dict(wipe, actors=wipe["actors"][:2]+[dict(reserve, facet_state=2, turn_count=1)])
        down = dict(wipe, actors=wipe["actors"][:2]+[dict(reserve, facet_state=4, hp=0)])
        trace.write_text("".join(json.dumps(r)+"\n" for r in (start, wipe, active, down, end, terminal)))
        activity = summarize(logs)["activity"]
        self.assertTrue(activity[3]["entered_from_reserve"])
        self.assertEqual(activity[3]["max_turn"], 1)
        self.assertEqual(activity[3]["ai_choices"], 1)
        self.assertEqual(activity[3]["hp_lost"], 100)
        self.assertEqual(activity[2]["hp_lost"], 0)

    def test_requires_automatic_wipe_evidence(self):
        with self.assertRaisesRegex(ValueError, "party wipe"):
            summarize(self.run_log(1, 0, hp=30))
        with self.assertRaisesRegex(ValueError, "manual"):
            summarize(self.run_log(2, 0, manual=True))
        logs = self.run_log(3, 0)
        with (logs / "combat-inputs.jsonl").open("a") as stream:
            stream.write('{"observation":"timeout"}\n')
        with self.assertRaisesRegex(ValueError, "boundary"):
            summarize(logs)


if __name__ == "__main__":
    unittest.main()
