"""Isolated binary range and recorded-trace contracts."""
from pathlib import Path
import tempfile
import unittest
import survey
import gate_report
import hashlib


class Contracts(unittest.TestCase):
    def test_quick_pack_preserves_inputs_and_routes(self):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            (root / "party.dat").write_bytes(b"fixture")
            source = root / "cases.tsv"
            original = ("name\tworld\tarea\tlogical\tmode\tseconds\tdat\tshadows\n"
                        "1\tQ04\tCN11\tCN11\tmove\t32\tparty.dat\toriginal\n"
                        "2\tCOMBATWORLD\tM03\tM03\tbattle\t24\tparty.dat\t\n"
                        "3\tQ03\tXN04Y\tXN04Y\tstory\t32\tparty.dat\t\n"
                        "4\tM19\t1\t1\tgate\t40\tparty.dat\toriginal\n"
                        "5\tM19\t1\t1\tstill\t32\tparty.dat\t\n")
            source.write_text(original)
            survey.pack("demo", source, root / "full")
            survey.pack("demo", source, root / "short", quick=True)
            def lines(directory):
                return [row.split() for row in (root / directory / "demo.txt").read_text().splitlines()]
            full, short = lines("full"), lines("short")
            self.assertEqual([row[5] for row in short], ["9", "9", "9", "40", "32"])
            self.assertEqual([row[5] for row in full], ["32", "24", "32", "40", "32"])
            for a, b in zip(full, short):
                self.assertEqual(a[:5] + a[6:], b[:5] + b[6:])
            self.assertEqual(source.read_text(), original)
            source.write_text(original.replace("move\t32", "move\t10"))
            with self.assertRaises(ValueError):
                survey.pack("demo", source, root / "bad", quick=True)

    def test_worst_walk_second(self):
        # Count (t, t+1s], including an exact boundary. Exclude the slow warm-up and tail.
        ticks = [1, 10, 20, 22, 24, 26, 28, 30, 35, 40, 42, 44, 46, 48, 50, 99]
        self.assertEqual(survey.worst_walk_window(ticks, 10, 20, 50),
                         {"count": 2, "start_tick": 28, "end_tick": 38})
        self.assertEqual(survey.worst_walk_window(ticks, 10, 30, 40)["count"], 2)
        with self.assertRaises(ValueError):
            survey.worst_walk_window(ticks, 10, 42, 50)

    def test_taiping_routes(self):
        routes = Path(__file__).parent / "routes"
        for name, count, turns in [("q02_middle", 37, 7), ("q02_crossing", 33, 6)]:
            with self.subTest(name=name):
                _, size, holds = survey.walk_route(routes / (name + ".route"))
                self.assertEqual((size, holds), (count, turns))

    def test_walk(self):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            (root/"party.dat").write_bytes(b"fake party")
            source = root/"cases.tsv"
            source.write_text("name\tworld\tarea\tlogical\tmode\tseconds\tdat\n"
                              "1\tQ02\tQ02\tQ02\twalk\t32\tparty.dat\n")
            route = root/"demo.route"
            dest = root/"out"
            for malformed in (b"1 2 1\n", b"1 1 0\n2 3 0", b"0 1 1\nNaN 1 0", b"0 1 1\n1 2 1 script"):
                route.write_bytes(malformed)
                with self.assertRaises(ValueError):
                    survey.pack("demo", source, dest)
            route.write_bytes(b"1 2 1\r\n-34 56.7 0\r\n")
            survey.pack("demo", source, dest)
            self.assertEqual((dest/"demo.route").read_bytes(), route.read_bytes())
            index = (dest/"demo.txt").read_text()
            data = index.split()[-1]
            digest = hashlib.sha256(route.read_bytes()).hexdigest()
            ticks = "".join(f"{t}\n" for t in range(10, 32*600+11, 20))
            log = (f"begin demo--1 961 0\nsurvey demo--1 world=Q02 area=Q02 logical=Q02 mode=walk "
                   f"story=20300 viewport=1280x720 verified_frames=961 dat={data}\n"
                   f"walk_route targets=2 turns=1 holds=1 moving=220 walk_rad=-2.01 samples=961 "
                   f"finish=12010 route_sha256={digest}\nticks\n600 10\n{ticks}end demo--1\n")
            ((case,_),) = survey.read_bundle(index,log)
            self.assertEqual(case["windows"]["walk"]["intervals"],450)
            for mode, angle in (("walklow", "11.3"), ("walkflat", "1.6")):
                source_index = index.replace(" walk ", " " + mode + " ")
                tilted = log.replace("mode=walk ", "mode=" + mode + " ")
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(source_index, tilted))
                tilted = tilted.replace("walk_route ", f"walk_route pitch_min={angle} pitch_max={angle} ")
                self.assertEqual(len(list(survey.read_bundle(source_index, tilted))), 1)
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(source_index, tilted.replace("pitch_max=" + angle, "pitch_max=26")))
            self.assertEqual(case["windows"]["all"]["intervals"],810)
            for wrong in (log.replace("turns=1","turns=0"), log.replace("moving=220","moving=0"),
                          log.replace("finish=12010","finish=0"), log.replace("samples=961","samples=959")):
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(index,wrong))

    def test_gate_timing(self):
        samples = "60 30\n" + "".join(f"{t}\n" for t in range(30, 751, 2))
        route = [(0, 12250, -2024, -15094), (0, 12250, -2024, -15094),
                 (1, 12260, -2024, -15150), (2, 12290, -2024, -15190),
                 (3, 12340, -2024, -15205), (4, 12450, -2024, -15230),
                 (5, 12570, -2024, -15220), (6, 12486, -1833, -14500),
                 (7, 12570, -1833, -14300), (8, 12670, -1837, -14170),
                 (9, 12570, -1833, -14300), (4, 12486, -1833, -14500),
                 (5, 12570, -2024, -15220)]
        log = "".join(f"gate_point {30+i*60} {n} {x} {y} {z} 0 {int(i>0)}\n"
                      for i, (n, x, y, z) in enumerate(route))
        result = gate_report.report(log, samples)
        self.assertEqual(result["first_to_top"]["rolling_min"], 30)
        self.assertEqual([r["height_delta"] for r in result["stairs"]], [187, -187])
        with self.assertRaises(ValueError):
            gate_report.report(log.replace("-1837", "-2023"), samples)

    def test_ranges_and_evidence(self):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            (root / "a.dat").write_bytes(b"one")
            (root / "b.dat").write_bytes(b"two")
            source = root / "src.tsv"
            source.write_text("name\tworld\tarea\tlogical\tmode\tseconds\tdat\n"
                              "1\tQ04\tCN05\tCN05A\tmove\t32\ta.dat\n"
                              "2\tCOMBATWORLD\tM01\tM01\tbattle\t24\tb.dat\n"
                              "3\tCOMBATWORLD\tM02A\tM02A\tbattle\t24\tb.dat\n")
            dest = root / "bundle"
            survey.pack("s", source, dest)
            self.assertEqual((dest / "s.bin").read_bytes(), b"onetwo")
            index = (dest / "s.txt").read_text()
            self.assertEqual([x.split()[6] for x in index.splitlines()], ["0", "3", "3"])
            with self.assertRaises(FileExistsError):
                survey.pack("s", source, dest)
            with self.assertRaises(ValueError):
                survey.pack("../bad", source, root / "bad")
            samples = "600 10\n" + "".join(f"{t}\n" for t in range(10, 32 * 600 + 11, 20))
            proof = ("begin s--1 961 0\nsurvey s--1 world=Q04 area=CN05 logical=CN05A "
                     "mode=move story=91000 viewport=1280x720 verified_frames=961 dat=" + index.splitlines()[0].split()[-1] +
                     "\ncamera_sweep right_frames=240 left_frames=240 right_rad=6 left_rad=-6\n")
            trace = proof + "ticks\n" + samples + "end s--1\n"
            ((case, raw),) = survey.read_bundle(index, trace)
            self.assertEqual(raw, samples)
            self.assertEqual(case["from_first_scene"]["intervals"], 960)
            self.assertTrue(case["from_first_scene"]["steady_30"])
            short = index.replace("move 32 ", "move 9 ")
            quick = (proof.replace("961", "271").replace(" dat=", " screening=9 dat=")
                     + "ticks\n" + "\n".join(samples.splitlines()[:272]) + "\nend s--1\n")
            ((screen, _),) = survey.read_bundle(short, quick)
            self.assertEqual(screen["windows"]["all"]["intervals"], 240)
            self.assertEqual(screen["windows"]["sweep"]["intervals"], 180)
            self.assertGreaterEqual(screen["windows"]["rest"]["intervals"], 30)
            for table, data in [(short, trace), (index, quick)]:
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(table, data))
            gate = index.replace("Q04 CN05 CN05A move", "M19 1 1 gate")
            climb = (proof.split("camera_sweep")[0].replace("Q04 area=CN05 logical=CN05A", "M19 area=1 logical=1")
                     .replace("mode=move", "mode=gate") + "gate_walk ascents=2 descents=1 samples=960\n"
                     + "ticks\n" + samples + "end s--1\n")
            ((walk, _),) = survey.read_bundle(gate, climb)
            self.assertEqual(walk["proof"]["ascents"], "2")
            original = gate.splitlines()[0] + " original\n"
            lit = climb.replace(" dat=", " shadows=original dat=")
            self.assertEqual(len(list(survey.read_bundle(original, lit))), 1)
            for table, run in [(original, climb), (original, lit.replace("original", "off")),
                               (gate, lit), (original.strip() + " extra", lit)]:
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(table, run))
            for wrong in (climb.replace("descents=1", "descents=0"), climb.replace("samples=960", "samples=12")):
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(gate, wrong))
            desert = index.replace("Q04 CN05 CN05A", "M11 1 1")
            storm = trace.replace("world=Q04 area=CN05 logical=CN05A",
                                  "world=M11 area=1 logical=1 storm_frames=171 control_restored=1")
            ((sand, _),) = survey.read_bundle(desert, storm)
            self.assertEqual(sand["proof"]["storm_frames"], "171")
            self.assertEqual(sand["windows"], case["windows"])
            for wrong in (storm.replace("control_restored=1", "control_restored=0"),
                          storm.replace("storm_frames=171", "storm_frames=961")):
                with self.assertRaises(ValueError):
                    list(survey.read_bundle(desert, wrong))
            with self.assertRaises(ValueError):
                list(survey.read_bundle(index, trace.replace("world=Q04", "world=Q04 storm_frames=2 control_restored=1")))
            for stats in case["windows"].values():
                self.assertEqual(stats["rolling_min"], 30)
                self.assertEqual(stats["over_30hz"], 0)
            for bad in (trace + trace, trace[:-4], trace.replace("CN05A", "CN05B"),
                        trace.replace("1280x720", "960x540"), trace.replace("viewport=1280x720 ", ""),
                        trace.replace("verified_frames=961", "verified_frames=30"),
                        trace.replace("left_rad=-6", "left_rad=0"), trace.replace("961 0", "953 0"),
                        trace.replace("dat=", "dat=0"), trace.replace("\n30\n", "\n10\n")):
                with self.subTest(), self.assertRaises(ValueError):
                    list(survey.read_bundle(index, bad))


if __name__ == "__main__":
    unittest.main()
