"""A failed or partial attempt cannot promote a work to M01-verified."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase, main

from ledger import outcomes, verify_opening
from encounters import addon_source, sha


class AddonTest(TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / "game").mkdir()
        profile = self.root / "rules"
        library = profile / "library"
        library.mkdir(parents=True)
        self.entries = {}
        for name in ("game", "rules"):
            path = library / (name + ".p4mod")
            path.write_bytes(name.encode())
            self.entries[name] = dict(digest=sha(path))
        original = dict(base="base", order=["base","game"], saveBranch="isolated",
                        packages={"base": {}, "game": self.entries["game"]})
        (self.root / "game/profile.lock").write_text(json.dumps(original))
        (profile / "profile.json").write_text(json.dumps(dict(enabled=["game", "rules"])))
        self.lock = dict(original, order=["base","game","rules"],
                         packages=dict(original["packages"], rules=self.entries["rules"]),
                         resources={"rules/example": "rules"})

    def verify(self, **changes):
        (self.root / "rules/profile.lock").write_text(json.dumps(dict(self.lock, **changes)))
        return addon_source(self.root, self.entries, {"game":{"CA_MAX_HP":20}}, "rules")

    def test_same_parent_and_branch(self):
        self.assertEqual(self.verify(), {"CA_MAX_HP":20, "addonParent":"game"})

    def test_inactive_and_changed_inputs(self):
        for change in (dict(saveBranch="moved"), dict(resources={}), dict(order=["base","rules"]),
                       dict(packages=dict(self.lock["packages"], game={"digest":"other"}))):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.verify(**change)
        (self.root / "rules/library/game.p4mod").write_bytes(b"changed")
        with self.assertRaises(ValueError):
            self.verify()


class OutcomesTest(TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.source = {"suite": {"CA_MAX_HP": 50}}
        self.row = dict(id="suite", source=self.source["suite"])

    def check_rows(self, *rows):
        (self.root / "results.jsonl").write_text(
            "".join(json.dumps(row) + "\n" for row in rows), encoding="utf8")
        return outcomes(self.root, ["suite"], self.source, True)

    def test_error_is_retained(self):
        row = dict(self.row, failure="timeout", outcome="error")
        self.assertEqual(self.check_rows(row), {"suite": row})

    def test_matching_multi_turn_opening(self):
        trace = self.root / "combat-inputs.jsonl"
        stunt = [1001, 5501]
        receipt = {"openingStunt": stunt, "stuntCasts": 2}
        select = dict(event="requested_stunt_confirm", actor=1001, stunt=5501)
        queued = dict(select, event="requested_stunt_auto_target", turn=1)
        single = dict(select, event="requested_stunt_target_confirm", target=1)
        again = dict(event="repeat_combat_stunt", cast=2)
        def check(items, count=2):
            trace.write_text("".join(json.dumps(x)+"\n" for x in items),encoding="utf8")
            verify_opening(trace, receipt, stunt, count)
        good = [select, queued, again, select, single]
        check(good)
        for rows in [good[:-1], good+[single], good[:2]+good[3:],
                     [select, queued, again, single, select], good[:-1]+[dict(single, actor=1002)]]:
            with self.assertRaises(ValueError): check(rows)
        with self.assertRaises(ValueError): check(good, 1)

    def test_opening_checked_against_observation_and_receipt(self):
        trace = self.root / "combat-inputs.jsonl"
        stunt = [1001, 5500]
        receipt = {"openingStunt": stunt}
        command = '{"event":"requested_stunt_confirm","actor":1001,"stunt":5500}\n'
        trace.write_text('{"event":"scene_before_combat"}\n', encoding="utf8")
        verify_opening(trace, {}, None)
        with self.assertRaises(ValueError):
            verify_opening(trace, receipt, stunt)
        trace.write_text(command, encoding="utf8")
        verify_opening(trace, receipt, stunt)
        for wrong, expected in [({}, stunt), ({}, None), ({"openingStunt": [1001, 5501]}, [1001, 5501])]:
            with self.assertRaises(ValueError):
                verify_opening(trace, wrong, expected)
        trace.write_text(command * 2, encoding="utf8")
        with self.assertRaises(ValueError):
            verify_opening(trace, receipt, stunt)

    def test_game_over_needs_transition_and_record(self):
        row = dict(self.row, failure="game over", outcome="defeat")
        logs = self.root / "suite"
        logs.mkdir()
        (logs / "runtime.log").write_text("PALIV_COMBAT -> PALIV_GAME_OVER", encoding="utf8")
        with self.assertRaises(ValueError):
            self.check_rows(row)
        (logs / "combat-inputs.jsonl").write_text(
            '{"event":"end_sequence","result":0}\n', encoding="utf8")
        self.assertEqual(self.check_rows(row), {"suite": row})

    def test_cannot_drop_duplicate_or_relabel_attempts(self):
        row = dict(self.row, actual={})
        for records in [[], [row, row], [dict(row, source={})], [dict(row, failure="lost")]]:
            with self.subTest(rows=records), self.assertRaises(ValueError):
                self.check_rows(*records)


if __name__ == "__main__":
    main()
