import unittest
from timing import summarize


def log(ticks):
    return "6000 6000\n" + "\n".join(map(str, ticks))


class FrameTiming(unittest.TestCase):
    def test_cold_load_and_warmup_not_counted(self):
        samples = log([1, 100, 5600, 6200] + list(range(12000, 30001, 100)))
        result = summarize(samples, 1, 2)
        self.assertEqual(result["per_second"], [60, 60])
        self.assertEqual((result["fps"], result["rolling_min"], result["gaps_25ms"]), (60, 60, 0))
        self.assertEqual(result["p99_ms"], 16.667)

    def test_rolling_window_catches_stall_across_bucket_edge(self):
        ticks = list(range(6000, 24001, 100))
        ticks.remove(11900)
        ticks.remove(12100)
        result = summarize(log(ticks), 0)
        self.assertEqual(result["per_second"], [59, 59, 60])
        self.assertEqual(result["rolling_min"], 58)
        self.assertEqual(result["longest_25ms_streak"], 2)

    def test_refuse_bad_or_incomplete_trace(self):
        for ticks in ([6000, 6000, 18000], [6000, 11000], [12000, 8000], []):
            with self.assertRaises(ValueError):
                summarize(log(ticks), 0)
        with self.assertRaises(ValueError):
            summarize(log([6000, 12000]), 0, 2)

    def test_30hz_budget_and_consecutive_misses(self):
        ticks = list(range(6000, 24001, 200))
        result = summarize(log(ticks), 0)
        self.assertEqual((result["over_30hz"], result["rolling_below_30"]), (0, 0))
        self.assertEqual(result["rolling_min"], 30)
        self.assertTrue(result["steady_30"])
        # Average remains 30. Consecutive overruns and a short sliding
        # window under 30 must still be visible to the benchmark.
        ticks[37] += 1
        ticks[38] += 2
        result = summarize(log(ticks), 0)
        self.assertEqual(result["fps"], 30)
        self.assertEqual((result["over_30hz"], result["longest_over_30hz_streak"]), (2, 2))
        self.assertLess(result["rolling_min"], 30)
        self.assertGreater(result["rolling_below_30"], 0)
        self.assertFalse(result["steady_30"])

    def test_p95_uses_unrounded_budget(self):
        # Even at ~57 FPS the slow tail can fail the 30 Hz criterion.
        times = [6000]
        for i in range(100):
            times.append(times[-1] + (201 if i % 20 == 0 else 100))
        self.assertTrue(summarize(log(times), 0)["steady_30"])
        times[-1] += 101
        stats = summarize(log(times), 0)
        self.assertGreater(stats["rolling_min"], 30)
        self.assertFalse(stats["steady_30"])


if __name__ == "__main__":
    unittest.main()
