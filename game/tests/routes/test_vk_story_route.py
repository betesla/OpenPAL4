import json
from pathlib import Path
from subprocess import CompletedProcess
import tempfile
import unittest
from unittest.mock import patch

import run_vk_story_route as runner


class StoryRouteTests(unittest.TestCase):
    def test_expected_game_over_requires_receipts_and_exit_five(self):
        battle = {'file': 'logs/combat-inputs.jsonl', 'covers': 'battle',
                  'regex': r'"event":"end_sequence","result":0[\s\S]*"observation":"game_over"'}
        runtime = {'file': 'logs/runtime.log', 'covers': 'battle',
                   'regex': r'field encounter monster=m04-03-01[\s\S]*PALIV_GAME_OVER'}
        step = {'id': 'battle', 'args': ['--test-loaded-story', '22300', '--test-combat-inputs'],
                'expected_exit_code': 5, 'expect': [battle, runtime]}
        plan = {'seed': 23, 'checkpoint_only': True, 'coverage': {'battle': 'combat'}, 'steps': [step]}
        runner.validate(plan)
        for invalid in (-1, 1, 6, True):
            step['expected_exit_code'] = invalid
            with self.assertRaisesRegex(ValueError, 'invalid expected exit code'):
                runner.validate(plan)
        step['expected_exit_code'] = 5
        step['expect'] = [battle]
        with self.assertRaisesRegex(ValueError, 'needs battle result and GameOver'):
            runner.validate(plan)
        step['expect'] = [battle, runtime]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve(); save = root / 'source.dat'; save.write_bytes(b'checkpoint')
            previous = {'save': 'source.dat', 'save_sha256': runner.digest(save)}
            inputs = {'exe': 'game.exe', 'data': str(root), 'ui': str(root), 'config': None, 'variables': {}}
            def play(args, cwd, **kwargs):
                logs = cwd / 'logs'; logs.mkdir()
                (logs / 'runtime.log').write_text('test game seed after session initialization=23\nfield encounter monster=m04-03-01\nPALIV_GAME_OVER\n')
                (logs / 'combat-inputs.jsonl').write_text('{"event":"end_sequence","result":0}\n{"observation":"game_over"}\n')
                return CompletedProcess(args, 5)
            with patch.object(runner.subprocess, 'run', side_effect=play):
                self.assertTrue(runner.run_step(step, plan, root, inputs, previous, root)['passed'])
            def incomplete(args, cwd, **kwargs):
                result = play(args, cwd, **kwargs)
                (cwd / 'logs/runtime.log').write_text('test game seed after session initialization=23\nfield encounter monster=m04-03-01\n')
                return result
            with patch.object(runner.subprocess, 'run', side_effect=incomplete):
                self.assertFalse(runner.run_step(step, plan, root, inputs, previous, root)['passed'])
            def crash(args, cwd, **kwargs):
                result = play(args, cwd, **kwargs)
                result.returncode = -1
                return result
            with patch.object(runner.subprocess, 'run', side_effect=crash):
                self.assertFalse(runner.run_step(step, plan, root, inputs, previous, root)['passed'])
    def test_position_assertion_matches_one_complete_candidate(self):
        check = {"file": "logs/runtime.log", "covers": "portal",
                 "regex": r"event=transDir01 position=(?P<x>[^,]+),(?P<y>[^,]+),(?P<z>\S+)",
                 "position": {"points": [[-1010.5, -0.7, 1354.0], [-1099, -0.7, 489.6]], "tolerance": 0.15}}
        self.assertTrue(runner.matches_check(check, "event=transDir01 position=-1010.46,-0.671106,1354.03"))
        self.assertTrue(runner.matches_check(check, "event=transDir01 position=-1099,-0.7,489.6"))
        self.assertFalse(runner.matches_check(check, "event=transDir01 position=-1099,-0.7,1354.03"))
        self.assertFalse(runner.matches_check(check, "event=transDir02 position=-1010.46,-0.671106,1354.03"))
        self.assertFalse(runner.matches_check(check, "event=transDir01 position=-1010.46,nan,1354.03"))
        plan = {"seed": 23, "checkpoint_only": True, "coverage": {"portal": "interaction"},
                "steps": [{"id": "portal", "args": ["--test-loaded-story", "22300"], "expect": [check]}]}
        runner.validate(plan)
        check["position"]["points"] = [[1, 2]]
        with self.assertRaisesRegex(ValueError, "finite XYZ"):
            runner.validate(plan)
        check["regex"] = r"position=(?P<x>\d+)"
        with self.assertRaisesRegex(ValueError, "named x, y, z"):
            runner.validate(plan)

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
                self.assertIn("--hidden", args)
                self.assertNotIn("PAL4_TEST_DISPLAY", options["env"])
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

    def test_checkpoint_only_plan_requires_a_story_guard_on_each_root(self):
        step = {"id": "visit", "args": ["--test-loaded-story", "21700"],
                "expect": [{"file": "logs/runtime.log", "regex": "visited", "covers": "visit"}]}
        plan = {"seed": 23, "checkpoint_only": True, "coverage": {"visit": "interaction"}, "steps": [step]}
        runner.validate(plan)
        step["args"] = []
        with self.assertRaisesRegex(ValueError, "expected story"):
            runner.validate(plan)
        plan["checkpoint_only"] = False
        with self.assertRaisesRegex(ValueError, "New Game"):
            runner.validate(plan)


if __name__ == "__main__":
    unittest.main()
