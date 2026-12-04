import json
from pathlib import Path
from subprocess import CompletedProcess
import tempfile
import unittest
from unittest.mock import patch

import run_vk_story_route as runner


class StoryRouteTests(unittest.TestCase):
    def test_failed_stage_resumes_from_verified_save(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            executable = root / "game.exe"
            executable.write_bytes(b"test executable identity")
            plan = root / "plan.json"
            plan.write_text(json.dumps({
                "seed": 23,
                "coverage": {"opening": "main", "end": "ending"},
                "steps": [
                    {"id": "opening", "export_slot": 99,
                     "args": ["--test-title-new-game", "--test-stop-story", "10300"],
                     "expect": [{"file": "logs/runtime.log", "regex": "bow obtained", "covers": "opening"}]},
                    {"id": "ending", "after": "opening", "args": ["--test-loaded-story", "10300"],
                     "expect": [{"file": "logs/runtime.log", "regex": "ending reached", "covers": "end"}]},
                ],
            }), encoding="utf-8")
            output = root / "run"
            argv = ["route", str(plan), str(output), "--exe", str(executable), "--data", str(root), "--ui", str(root)]
            calls = []

            def play(args, cwd, **options):
                calls.append(cwd.parent.name)
                self.assertEqual(args[args.index("--test-game-seed") + 1], "23")
                self.assertEqual(options["env"]["PAL4_TEST_DISPLAY"], "1")
                logs = cwd / "logs"
                logs.mkdir()
                trace = "test game seed after session initialization=23\n"
                if cwd.parent.name == "opening":
                    self.assertFalse((cwd / "save/0.dat").exists())
                    (cwd / "save/99.dat").write_bytes(b"actual predecessor payload")
                    trace += "test title New Game activated via SDL\nbow obtained\ntest export saved slot=99\n"
                else:
                    self.assertEqual((cwd / "save/0.dat").read_bytes(), b"actual predecessor payload")
                    if cwd.name == "attempt-002" or cwd.parent.parent.name in {"next-build", "fixture-run"}:
                        trace += "ending reached\n"
                (logs / "runtime.log").write_text(trace, encoding="utf-8")
                return CompletedProcess(args, 0)

            with patch.object(runner.subprocess, "run", side_effect=play), patch("sys.argv", argv):
                self.assertEqual(runner.main(), 1)
            failed = runner.read_json(output / "results.json")
            self.assertEqual(failed["missing"], ["end"])
            self.assertFalse(failed["reached_ending"])
            with patch.object(runner.subprocess, "run", side_effect=play), patch("sys.argv", [*argv, "--resume"]):
                self.assertEqual(runner.main(), 0)
            self.assertEqual(calls, ["opening", "ending", "ending"])
            resumed = runner.read_json(output / "results.json")
            self.assertEqual(resumed["covered"], ["end", "opening"])
            self.assertTrue(resumed["reached_ending"])
            executable.write_bytes(b"new executable identity")
            next_build = root / "next-build"
            replay = [*argv[:2], str(next_build), *argv[3:], "--replay-step", "ending", "--from-run", str(output)]
            with patch.object(runner.subprocess, "run", side_effect=play), patch("sys.argv", replay):
                self.assertEqual(runner.main(), 0)
            self.assertEqual(calls[-1], "ending")
            replayed = runner.read_json(next_build / "results.json")
            self.assertEqual(replayed["origin"], "checkpoint")
            self.assertEqual(replayed["missing"], ["opening"])
            fixture_run = root / "fixture-run"
            fixture = output / resumed["steps"]["opening"]["save"]
            replay = [*argv[:2], str(fixture_run), *argv[3:], "--case", "ending", "--fixture-save", str(fixture)]
            with patch.object(runner.subprocess, "run", side_effect=play), patch("sys.argv", replay):
                self.assertEqual(runner.main(), 0)
            imported = runner.read_json(fixture_run / "results.json")
            self.assertEqual(imported["origin"], "fixture_save")
            self.assertEqual(list(imported["steps"]), ["ending"])
            self.assertEqual(runner.digest(fixture), resumed["steps"]["opening"]["save_sha256"])

    def test_rejects_combat_fixture_cheat(self):
        with self.assertRaisesRegex(ValueError, "overrides runner-owned arguments"):
            runner.validate({"seed": 1, "coverage": {"battle": "combat"}, "steps": [
                {"id": "battle", "args": ["--test-title-new-game", "--test-combat-low-monster-hp"], "expect": []},
            ]})


if __name__ == "__main__":
    unittest.main()
