"""Small synthetic fixtures; no game files or graphics device required."""

import hashlib
import json
import re
import struct
from unittest.mock import patch
import tempfile
import unittest
from pathlib import Path

from PIL import Image

if __package__:
    from .original_observation.secondary_display import placement
    from .effect_compare import EXTENDED_TIMES, TIMES, collect, generate
    from .effect_original_fixture import HASHES, generate as fixture
    from .effect_inventory import inventory
    from .effect_original_sample import event
    from .effect_sheets import compare, export
    from .effect_verification import alignment, camera_errors, similarity
    from .effect_progress import progress
    from .effect_queue import plan
    from .effect_frame_gate import check_receipt, _measure
    from .effect_original_clock import OriginalClock, admission_sample, observed_first_step
else:
    from original_observation.secondary_display import placement
    from effect_compare import EXTENDED_TIMES, TIMES, collect, generate
    from effect_original_fixture import HASHES, generate as fixture
    from effect_inventory import inventory
    from effect_original_sample import event
    from effect_sheets import compare, export
    from effect_verification import alignment, camera_errors, similarity
    from effect_progress import progress
    from effect_queue import plan
    from effect_frame_gate import check_receipt, _measure
    from effect_original_clock import OriginalClock, admission_sample, observed_first_step


class EffectCompareTest(unittest.TestCase):
    def test_background_placement_uses_current_secondary_mode(self):
        primary = ("main", True, (3840, 2160), (0, 0, 3840, 2160))
        other = ("other", False, (2560, 1440), (3840, 0, 7680, 2160))
        with self.assertRaises(RuntimeError):
            placement([primary, other], (0, 0))
        scaled = ("secondary", False, (3840, 2160), (-2560, 0, 0, 1440))
        first = placement([primary, other, scaled], (0, 0))
        self.assertEqual(first["device"], "secondary")
        # The window moves to avoid the cursor, never the other way around.
        second = placement([scaled], (first["x"] + 20, first["y"] + 20))
        self.assertGreater(second["x"], first["x"] + 800)
        self.assertLess(second["x"] + 800, 0)

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.inventory = self.root / "inventory.json"
        self.inventory.write_text(
            json.dumps(
                {
                    "effects": [
                        {"id": "A.2", "file": "A.2.eft", "type": "eft"},
                        {"id": "A.2", "file": "A.2.hef", "type": "hef"},
                    ]
                }
            ),
            encoding="utf-8",
        )
        self.vk = self.root / "vk/A.2"
        self.rw = self.root / "original/A.2"
        self.vk.mkdir(parents=True)
        self.rw.mkdir(parents=True)
        self.tsv = self.root / "vk/capture.tsv"
        self.tsv.write_text(
            "stem\tms\tstatus\ttriangles\terror\n"
            "A.2\t100\tvisible\t4\t\nA.2\t300\tended\t0\t\n",
            encoding="utf-8",
        )
        self.image = Image.new("RGB", (8, 8))
        self.image.putpixel((3, 3), (255, 100, 0))
        self.image.save(self.vk / "100.bmp")

    def test_pair_only_matching_samples_and_never_auto_approve(self):
        self.image.save(self.rw / "300.png")
        self.assertEqual(collect(self.inventory, self.root)[0]["pairs"], 0)
        self.image.save(self.rw / "100.png")
        (self.rw / "timing.json").write_text(
            '{"100":112,"300":300}', encoding="utf-8-sig"
        )
        eft, hef = collect(self.inventory, self.root)
        self.assertEqual(eft["pairs"], 1)
        self.assertTrue(eft["offset"] and eft["missing"])
        self.assertEqual([f["ms"] for f in eft["frames"]], list(TIMES))
        self.assertEqual(eft["frames"][0]["at"], 112)
        self.assertNotIn("frames", hef)
        self.assertNotIn("status", eft)

    def test_capture_clocks_and_late_pairs(self):
        source = (Path(__file__).resolve().parents[2] / "game/tests/vulkan/effect_capture.cpp").read_text()
        for name, times in (("samples", TIMES), ("extended", EXTENDED_TIMES)):
            data = re.search(rf"{name}\[\] = \{{([^}}]+)\}}", source)[1]
            self.assertEqual(tuple(map(int, data.split(","))), times)
            self.assertEqual(tuple(sorted(set(times))), times)
            self.assertTrue(all(t * 60 % 1000 == 0 for t in times))
        self.assertTrue(set(TIMES) < set(EXTENDED_TIMES))
        for folder, suffix in ((self.rw, "png"), (self.vk, "bmp")):
            self.image.save(folder / ("5500." + suffix))
        (self.rw / "timing.json").write_text('{"5500":5501}')
        with self.tsv.open("a") as output:
            output.write("A.2\t5500\tvisible\t4\t\n")
        self.assertEqual(collect(self.inventory, self.root)[0]["pairs"], 0)
        export(self.inventory, self.root, EXTENDED_TIMES)
        row, = json.loads((self.root / "metrics.json").read_text(encoding="utf-8"))
        self.assertEqual((row["samples"], row["visible_pairs"], row["preview_ms"]), (1, 1, 5500))
        with Image.open(self.root / row["file"]) as sheet:
            self.assertEqual(sheet.height, 80 + len(EXTENDED_TIMES) * 392)

    def test_raw_rgb_ignores_black_background_and_is_symmetric(self):
        black = Image.new("RGB", self.image.size)
        self.assertIsNone(similarity(black, black))
        self.assertEqual(similarity(black, self.image), 0)
        a, b = black.copy(), black.copy()
        a.putpixel((0, 0), (100, 0, 0))
        b.putpixel((0, 0), (90, 0, 0))
        self.assertEqual(similarity(a, b), .9)
        self.assertEqual(similarity(b, a), .9)
        with self.assertRaises(ValueError):
            similarity(a, b.resize((4, 4)))

    def test_single_credit_verifies_owner_and_every_callback(self):
        start = dict(pid=3, request=4000, active_request=4000, accepted=True,
                     phase="held", remaining=0, depth=0, arm_source="checkpoint",
                     step_ms=17, completed=0, granted=0, nested=0, callbacks=0,
                     clock_reads=0, clock_ms=0xfffffff8)
        check_receipt(start, 3, 4000)
        row = dict(start, request=4001, active_request=4001, completed=1, granted=1,
                   callbacks=1, clock_reads=1, clock_ms=9)
        check_receipt(row, 3, 4001, start)
        for key, bad in (("pid", 4), ("phase", "running"), ("accepted", False),
                         ("depth", 1), ("active_request", 4000), ("completed", 2),
                         ("nested", 1), ("callbacks", 2), ("clock_reads", 0), ("clock_ms", 10)):
            with self.subTest(key=key), self.assertRaises(RuntimeError):
                check_receipt(dict(row, **{key: bad}), 3, 4001, start)

    def test_held_frames_never_interpolate_missing_updates(self):
        class Gate:
            current_dialog = 1
            request = 4001
            pid = 3
            receipt = {"clock_ms": 301}
            elapsed = 17

            def snapshot(self):
                return 1, self.receipt["clock_ms"], 0.0, self.elapsed + 1, self.elapsed + 2

            def active(self):
                return 7, self.elapsed, (1, 2, 3)

            def advance(self, measuring):
                self.request += 1
                self.elapsed += 17
                self.receipt["clock_ms"] += 17
                return None, None, 123

            def group_slots(self, dialog, **kwargs):
                return []

            nested_state = nested_order = group_slots

        gate = Gate()
        gate.clock = gate
        args = gate, self.rw, (34,), lambda: "image", 100, (1, 284, 0.0, 7, 8), 106
        gate.elapsed = 34
        with self.assertRaisesRegex(RuntimeError, "elapsed"):
            _measure(*args)
        self.assertFalse((self.rw / "replay.tsv").exists())
        gate.elapsed = 17
        self.assertEqual(_measure(*args), ({34: "image"}, {"34": 34}))
        self.assertEqual((self.rw / "replay.tsv").read_text().splitlines(),
                         ["100\t7\t8", "17\t106\t18\t19\t0", "34\t123\t35\t36\t34"])

    def test_replay_requires_unbroken_rng_and_simulation_clock(self):
        rows = "17\t117\t11\t2\t0\n34\t134\t12\t3\t34\n"
        (self.rw / "replay.tsv").write_text("1 2 3\n" + rows)
        vk = "ms\tcrt\trange\ttarget\n17\t11\t2\t0\n34\t12\t3\t34\n"
        trace = self.vk / "rng.tsv"
        trace.write_text(vk)
        self.assertEqual(alignment(self.rw, self.vk)[34], (34, True))
        for bad in ("18\t11\t2", "17\t15\t2", "17\t11\t5"):
            trace.write_text(vk.replace("17\t11\t2", bad))
            self.assertFalse(alignment(self.rw, self.vk)[34][1])
        trace.write_text(vk)
        (self.rw / "replay.tsv").write_text("1 2 3\n34 134 12 3 34\n")
        trace.write_text(vk.replace("17\t11\t2\t0\n", ""))
        self.assertFalse(alignment(self.rw, self.vk)[34][1])

    def test_pose_audit_requires_all_steps_and_complete_rng(self):
        (self.rw / "replay.tsv").write_text("1 2 3\n17 117 1 2 17\n34 134 3 4 0\n")
        trace = "ms\tcrt\trange\ttarget\n17\t1\t2\t17\n34\t3\t4\t0\n"
        (self.vk / "rng.tsv").write_text(trace)
        (self.rw / "pose.tsv").write_text("17 1 0 0 0 1 0 0 0 1 2 3 4\n34 1 0 0 0 1 0 0 0 1 1 3 4\n")
        header = "tick ms eye_x eye_y eye_z at_x at_y at_z\n"
        good = header + "1 17 2 3 4 0 0 2\n2 34 1.25 3 4 0 0 1\n"
        pose = self.vk / "camera.tsv"
        pose.write_text(good)
        self.assertEqual(camera_errors(self.rw, self.vk), (2, .25, 0))
        for bad in (good.replace("1.25", "nan"), good.replace("2 34", "2 33"),
                    good.replace("0 0 2", "0 0 0"), good + "extra\n", header):
            pose.write_text(bad)
            self.assertIsNone(camera_errors(self.rw, self.vk))
        pose.write_text(good)
        for bad in (trace.replace("34\t3\t4\t0\n", ""), trace + "51\t5\t6\t0\n",
                    trace.replace("34\t3", "34\t1")):
            (self.vk / "rng.tsv").write_text(bad)
            self.assertIsNone(camera_errors(self.rw, self.vk))
            issues = []
            alignment(self.rw, self.vk, issues)
            self.assertTrue(issues)

    def test_alignment_reports_first_specific_problem_and_preserves_invalidity(self):
        replay = self.rw / "replay.tsv"
        trace = self.vk / "rng.tsv"
        trace.write_text("ms\tcrt\trange\ttarget\n17\t11\t2\t0\n34\t12\t3\t34\n51\t13\t4\t51\n")
        cases = (
            ("34 117 11 2 0\n34 134 12 3 34\n51 151 13 4 51\n", "任务时钟间隔"),
            ("17 117 99 2 0\n34 134 12 3 34\n51 151 13 4 51\n", "CRT 随机状态不符"),
            ("17 117 11 9 0\n34 134 12 3 34\n51 151 13 4 51\n", "范围随机状态不符"),
            ("18 117 11 2 0\n34 134 12 3 34\n51 151 13 4 51\n", "时间或采样点不符"),
        )
        for rows, expected in cases:
            with self.subTest(expected=expected):
                replay.write_text("1 2 3\n" + rows)
                problems = []
                frames = alignment(self.rw, self.vk, problems)
                self.assertEqual(len(problems), 1)
                self.assertIn(expected, problems[0])
                self.assertFalse(frames[34][1])
                self.assertFalse(frames[51][1])

    def test_batch_retake_and_unregistered_issue_status(self):
        ledger = self.root / "ledger.csv"
        ledger.write_text("file,issue,status,evidence\n", encoding="utf-8")
        batches = []
        def batch(name, row):
            folder = self.root / name
            folder.mkdir()
            (folder / "metrics.json").write_text(json.dumps([{"id": "A.2", **row}]), encoding="utf-8")
            batches.append(folder)
        def result():
            return {r[0]: r for r in progress(self.inventory, ledger, batches)}["A.2.eft"]
        batch("complete", {"gate": "达标", "category": "有共同可见帧", "min_rgb": .96, "synced": 2, "rgb_frames": 2})
        self.assertEqual(result()[1:4], ("已达标", "达标", "96.00%"))
        batch("desynced", {"gate": "仅参考", "category": "有共同可见帧", "desync": "CRT 随机状态不符"})
        batch("missing", {"gate": "未同步", "category": "缺帧"})
        self.assertEqual(result()[1:4], ("已达标", "达标", "96.00%"))
        batch("real_failure", {"gate": "未达标", "category": "有共同可见帧", "min_rgb": .78, "worst_ms": 300, "synced": 2, "rgb_frames": 2})
        self.assertEqual(result()[1:4], ("待修复", "未达标", "78.00%"))
        self.assertIn("最低帧 300 ms", result()[6])

    def test_minimum_not_average_controls_gate_and_gap_is_not_success(self):
        (self.rw / "timing.json").write_text('{"17":17,"34":34}')
        (self.rw / "replay.tsv").write_text("1 2 3\n17 117 11 2 17\n34 134 12 3 34\n")
        trace = self.vk / "rng.tsv"
        vk = "ms\tcrt\trange\ttarget\n17\t11\t2\t17\n34\t12\t3\t34\n"
        trace.write_text(vk)
        with self.tsv.open("a") as output:
            for ms in (17, 34):
                output.write(f"A.2\t{ms}\tvisible\t4\t\n")
                self.image.save(self.rw / f"{ms}.png")
                self.image.save(self.vk / f"{ms}.bmp")
        def gate():
            export(self.inventory, self.root, (17, 34))
            return json.loads((self.root / "metrics.json").read_text(encoding="utf-8"))[0]["gate"]
        self.assertEqual(gate(), "达标")
        self.image.putpixel((3, 3), (210, 100, 0))
        self.image.save(self.vk / "34.bmp")
        self.assertEqual(gate(), "未达标")
        trace.write_text(vk.replace("11\t2", "11\t7"))
        self.assertEqual(gate(), "仅参考")

    def test_retirement_only_excludes_later_targets(self):
        (self.rw / "retired.txt").write_text("310")
        self.assertEqual(len(collect(self.inventory, self.root)[0]["frames"]), len(TIMES))
        (self.rw / "replay.tsv").write_text("1 2 3\n310 400 12 3 300\n")
        entry = collect(self.inventory, self.root)[0]
        self.assertEqual([f["ms"] for f in entry["frames"]], [100, 300])
        self.assertTrue(entry["missing"])

    def test_issue_history_is_separate_from_visual_gate(self):
        ledger = self.root / "ledger.csv"
        header = "file,issue,status,evidence\n"
        record = "a.2.eft,orientation,已修复,readback\n"
        ledger.write_text(header + record, encoding="utf-8")
        (self.root / "metrics.json").write_text('[{"id":"A.2","gate":"未达标"}]', encoding="utf-8")
        def results():
            return {r[0]: r for r in progress(self.inventory, ledger, [self.root])}
        self.assertEqual(results()["A.2.eft"][1:3], ("已修复", "未达标"))
        self.assertEqual(results()["A.2.hef"][1], "待挂接")
        ledger.write_text(header + record + "A.2.eft,tail,待修复,3000 ms\n", encoding="utf-8")
        self.assertEqual(results()["A.2.eft"][1], "待修复")
        self.assertIn("orientation", results()["A.2.eft"][6])
        ledger.write_text(header + record * 2, encoding="utf-8")
        with self.assertRaises(ValueError):
            results()

    def test_queue_keeps_attachments_and_completed_results_out_of_retake(self):
        progress_file = self.root / "progress.csv"
        for gate, state, result in [
            ("达标", "已修复", []), ("未达标", "待修复", []), ("未同步", "缺资源", []),
            ("仅参考", "待复拍", [{"family": "short", "retry": True, "names": ["A.2"]}]),
            ("未同步", "待验收", [{"family": "short", "retry": False, "names": ["A.2"]}]),
        ]:
            progress_file.write_text(f"特效文件,RGB验收,处理状态\nA.2.eft,{gate},{state}\n",
                                     encoding="utf-8-sig")
            self.tsv.write_text("stem\tms\tstatus\nA.2\t1000\tended\n")
            self.assertEqual(plan(self.inventory, progress_file, self.tsv), result)
        with self.assertRaises(ValueError):
            plan(self.inventory, progress_file, self.tsv, 0)

    def test_cold_load_requires_two_actual_admission_observations(self):
        first = (16, 358, .017, 1, 17, 98, 101, 355, ())
        second = (17, *first[1:])
        settled = (21, 380, .001, 1, 38)
        self.assertEqual(observed_first_step([first, second], settled, 100), second)
        self.assertEqual(observed_first_step([first, second, second], settled, 100), second)
        self.assertIsNone(observed_first_step([second, second], settled, 100))
        reset = (18, 358, 0., *second[3:])
        handoff = (18, 379, .021, *second[3:])
        self.assertEqual(observed_first_step([first, second, reset, handoff], settled, 100), second)
        changed = (18, 379, .021, 1, 17, 99, 101)
        self.assertIsNone(observed_first_step([first, second, reset, changed], settled, 100))
        for prior in [[], [second], [first, (17, 358, .017, 1, 17, 99, 101)]]:
            self.assertIsNone(observed_first_step(prior, settled, 100))
        for bad in [(21, 379, .001, 1, 38), (21, 380, .001, 2, 38),
                    (120, 459, .001, 1, 117)]:
            self.assertIsNone(observed_first_step([first, second], bad, 100))
        self.assertIsNone(observed_first_step([first, second], settled, 17))

    def test_admission_edge_survives_callback_handoff(self):
        edge = admission_sample(None, 388, 390, 375)
        self.assertEqual(edge, (388, 375))
        self.assertEqual(admission_sample(edge, 389, 390, None), edge)
        self.assertEqual(admission_sample(edge, 405, 406, None), (405, 406))
        self.assertEqual(admission_sample((0xfffffffe, 8), 2, 9, None), (0xfffffffe, 8))
        self.assertEqual(admission_sample((0xfffffffe, 8), 15, 10, 0), (15, 0))

    def test_nested_queue_order_uses_slot_paths_not_timestamps(self):
        # Synthetic private reader; no Windows APIs or running game required.
        clock = OriginalClock.__new__(OriginalClock)
        data = bytearray(0x9000)
        clock.read = lambda addr, n: bytes(data[addr:addr+n])
        def children(dialog, records, objects):
            struct.pack_into("<II", data, dialog + 112, records, records + 20*len(objects))
            for slot, obj in enumerate(objects):
                struct.pack_into("<I", data, records + slot*20 + 16, obj)
                if not obj:
                    continue
                child, queue, head, node, task = (obj+k for k in (160, 512, 560, 600, 640))
                struct.pack_into("<I", data, obj, 0x84A6C0)
                data[obj+6] = 1
                struct.pack_into("<I", data, obj+92, child)
                struct.pack_into("<I", data, child+8, queue)
                struct.pack_into("<II", data, queue+4, head, 1)
                struct.pack_into("<I", data, head, node)
                struct.pack_into("<I", data, node+8, task)
                struct.pack_into("<f", data, task+24, .017)
        children(128, 1024, [0, 0x4000])
        children(0x4000+160, 2048, [0x5000, 0x3000])
        group = 0x6000
        dialog = 0x4000 + 160
        struct.pack_into("<I", data, dialog + 12, group)
        clock.word = lambda addr: group if addr == 0x8F6068 else struct.unpack_from("<I", data, addr)[0]
        for offset, head, obj in ((152, 0x7000, 0x5000), (176, 0x7100, 0x3000)):
            struct.pack_into("<II", data, group + offset + 4, head, 1)
            struct.pack_into("<I", data, head, head + 32)
            struct.pack_into("<III", data, head + 32, head, head, obj)
        # Queue 152 comes first despite having the higher payload address.
        self.assertEqual(list(clock.group_slots(dialog)), [(152, 0), (176, 1)])
        struct.pack_into("<I", data, 0x7020, 0x7020)
        self.assertEqual(list(clock.group_slots(dialog)), [(176, 1)])
        self.assertEqual(list(clock.group_slots(96)), [])
        self.assertEqual(clock.nested_order(dialog), [("1",), ("0",)])
        task = 0x4000 + 640
        struct.pack_into("<IB", data, task, 0x84B130, 1)
        struct.pack_into("<I", data, task + 32, 0x3f000000)
        struct.pack_into("<I", data, task + 40, 2)
        self.assertEqual(list(clock.running_wobbles(dialog)), [])
        struct.pack_into("<I", data, task + 40, 3)
        probes = []
        list(clock.nested_state(128, probes=probes))
        self.assertEqual(probes, [(task + 32, 0x3f000000)])
        data[task + 4] = 0
        self.assertEqual(list(clock.running_wobbles(dialog)), [])
        self.assertEqual(list(clock.nested_state(128)), [
            ("1", 17, "root"), ("1.0", 17, "after"), ("1.1", 17, "before")])

    def test_scene_origin_and_cue_spacing(self):
        files = {"script.cs": b"", "Q01.cs": b"void func2001(){}"}
        for name, content in files.items():
            (self.root / name).write_bytes(content)
        (self.root / "A.eft").write_bytes(b"data")
        order = self.root / "order.txt"
        order.write_text("A")
        out = self.root / "fixture"
        with patch.dict(HASHES, {k: hashlib.sha256(v).hexdigest() for k, v in files.items()}):
            fixture(self.root, self.root, order, out, (7, 48))
            scene = (out / "content/gamedata/editData/script/Q01.cs").read_text()
            self.assertIn('giEffectPlay("QA0000", 1, 7.0, 49.0, 1.0);', scene)
            self.assertEqual(json.loads((out / "origins.json").read_text()), {"A": [7, 48, 1]})
            delay = re.search(r"giEffectPlay[^;]+;\s*giWait\(([.0-9]+)\)", scene)[1]
            self.assertGreater(float(delay) * 1000, max(EXTENDED_TIMES) + 65)
            self.assertEqual(float(delay), 7.5)
            synced = self.root / "synced"
            fixture(self.root, self.root, order, synced, (7, 48), sync=True)
            synced_scene = (synced / "content/gamedata/editData/script/Q01.cs").read_text()
            synced_delay = re.search(r"giEffectPlay[^;]+;\s*giWait\(([.0-9]+)\)", synced_scene)[1]
            self.assertEqual(float(synced_delay), 5.0)
            lowered = self.root / "lowered"
            fixture(self.root, self.root, order, lowered, offset_y=-35)
            scene = (lowered / "content/gamedata/editData/script/Q01.cs").read_text()
            self.assertIn('giEffectPlay("QA0000", 1, 5000.0, 965.0, 1.0);', scene)
            order.write_text("A\nB")
            with self.assertRaisesRegex(ValueError, "single effect"):
                fixture(self.root, self.root, order, self.root / "second", (7, 48))

    def test_isolated_cues_reload_the_arena_without_rewriting_efx(self):
        files = {"script.cs": b"", "Q01.cs": (
            b"void Q01_N01_init(){if (global_mvar == 10100){func2001();}}\n"
            b"void func2001(){}")}
        for name, content in files.items():
            (self.root / name).write_bytes(content)
        order = self.root / "order.txt"
        order.write_text("A\nB\nC\n")
        for name in "ABC":
            (self.root / (name + ".eft")).write_bytes(name.encode())
        out = self.root / "isolated"
        with patch.dict(HASHES, {k: hashlib.sha256(v).hexdigest() for k, v in files.items()}):
            fixture(self.root, self.root, order, out, isolate=True, sync=True, frame_gate=True)
        data = out / "content/gamedata"
        script = (data / "editData/script/Q01.cs").read_text()
        self.assertEqual(script.count('giArenaLoad("Q01", "N01", "", true)'), 2)
        self.assertEqual(script.count('giCameraPrepare("FXQ")'), 3)
        self.assertEqual(script.count("giPlayerUnLock();"), 1)
        self.assertLess(script.index("giPlayerUnLock();"), script.index("QA0000"))
        for i, name in enumerate("ABC"):
            label = f"QA{i:04}"
            self.assertEqual(script.count(label), 1)
            self.assertEqual((data / "effect/script" / (label + ".eft")).read_bytes(), name.encode())

    def test_private_room_keeps_sector_bounds_and_refuses_unknown_assets(self):
        if __package__:
            from .effect_original_stage import empty_room, make_stage
        else:
            from effect_original_stage import empty_room, make_stage
        def chunk(code, data):
            return struct.pack("<III", code, len(data), 0) + data
        header = struct.pack("<III", 0, 1, 3) + bytes(range(32))
        vertices = bytes(range(36))
        tail = bytes(range(3 * 24 + 8))
        payload = chunk(1, header + vertices + tail)
        raw = chunk(11, chunk(10, chunk(9, payload)))
        stage = bytearray(raw)
        empty_room(stage, 0, len(stage))
        self.assertEqual(stage, raw[:92] + vertices[:12]*3 + tail)
        for file in ("N01.bsp", "N01_clipNA.dff"):
            (self.root / file).write_bytes(raw)
        with self.assertRaisesRegex(ValueError, "unexpected Q01"):
            make_stage(self.root, self.root / "fixture")
        self.assertFalse((self.root / "fixture").exists())

    def test_uniform_and_bad_or_missing_evidence(self):
        Image.new("RGB", (8, 8), "blue").save(self.rw / "100.png")
        (self.rw / "timing.json").write_text('{"100":', encoding="utf-8")
        (self.rw / "300.png").write_bytes(b"bad")
        eft, _ = collect(self.inventory, self.root)
        self.assertTrue(eft["empty"] and eft["unknown"] and eft["broken"])
        self.assertEqual(eft["frames"][0]["left"], "blank")
        self.assertIsNone(eft["frames"][0]["at"])
        self.assertEqual(eft["frames"][1]["left"], "broken")

    def test_metric_requires_same_extent_and_ignores_missing_pairs(self):
        self.assertEqual(compare(self.image, self.image)[0], 0)
        with self.assertRaises(ValueError):
            compare(self.image, self.image.resize((2, 3)))
        self.image.save(self.rw / "100.png")
        (self.rw / "timing.json").write_text('{"100":101}')
        export(self.inventory, self.root)
        (row,) = json.loads((self.root / "metrics.json").read_text(encoding="utf-8"))
        self.assertEqual(row["samples"], 1)
        self.assertEqual(row["vk_rgb_ratio"], 1)
        self.assertTrue((self.root / row["file"]).is_file())
        self.assertEqual(row["original_peak_ms"], 100)

    def test_cue_is_bound_to_the_private_game_and_exact_alias(self):
        row = {
            "event": "override",
            "pid": 21,
            "resource": r"script\QA0032.eft",
            "time_utc": "2026-12-15T04:09:30.852Z",
        }
        self.assertIsNone(event(json.dumps(row), 22))
        self.assertEqual(event(json.dumps(row), 21)[0], 32)
        row["resource"] = "other.eft"
        self.assertIsNone(event(json.dumps(row), 21))

    def test_inventory_keeps_invalid_files_separate(self):
        (self.root / "a.eft").write_bytes(bytes(20))
        (self.root / "b.hef").write_bytes(bytes(6))
        a, b = inventory(self.root)["effects"]
        self.assertNotIn("error", a)
        self.assertIn("error", b)
        self.assertEqual(b["type"], "hef")

    def test_report_escapes_diagnostic_text(self):
        with self.tsv.open("a", encoding="utf-8") as output:
            output.write("A.2\t-\terror\t-\t</script><script>bad()</script>\n")
        generate(self.inventory, self.root)
        page = (self.root / "index.html").read_text(encoding="utf-8")
        self.assertEqual(page.count("</script>"), 1)
        self.assertNotIn("__ITEMS__", page)
        self.assertIn("Promise.all([panel(e,f,true),panel(e,f,false)])", page)


if __name__ == "__main__":
    unittest.main()
