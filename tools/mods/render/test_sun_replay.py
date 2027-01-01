"""Offline verifier tests. These deliberately synthetic samples are not player evidence."""
import json
import unittest

from sun_replay import audit, gpu_samples

PRIMARY = ("directional requested=query shader=rayQueryEXT draws=2 triangles=5 "
           "gpuFragments=40 gpuQueries=34 gpuHits=19 gpuDynamicHits=5 gpuActorHits=3")
BOUNCE = ("directional bounce requested=query shader=rayQueryEXT draws=2 triangles=5 "
          "reflectionQueries=40 reflectionHits=10 litReflections=8 "
          "indirectQueries=31 indirectHits=6 litIndirect=4 visibilityQueries=14 obstructions=2")
RASTER = "directional requested=query shader=raster draws=2 triangles=5 gpu=unavailable"


def sample(sequence, ms, usage=None):
    return "I PAL4: surface-gpu " + json.dumps(dict(schema=1, vendor=1, device=2, rayQueryDevice="ready",
        timestamps=int(ms is not None), sceneSequence=sequence, sceneGpuMs=ms, estimatedUsageBytes=usage))


class LightingReport(unittest.TestCase):
    def test_mixed_ray_frames(self):
        report = audit("\n".join([RASTER, PRIMARY, BOUNCE]), "query", "ray", True)
        self.assertEqual(report["rasterReports"], 1)
        self.assertEqual(report["sampledTotals"]["gpuActorHits"], 3)

    def test_fallback(self):
        self.assertEqual(audit(RASTER, "query", "raster")["reports"], 1)
        self.assertEqual(audit("", "off", "off")["sampledFrames"], 0)
        with self.assertRaises(ValueError):
            audit(RASTER, "query", "ray")
        with self.assertRaises(ValueError):
            audit(RASTER + " gpuQueries=8", "query", "raster")

    def test_missing_inconsistent_and_unrelated(self):
        for text in (PRIMARY, BOUNCE, PRIMARY.replace("gpuHits=19", "gpuHits=50") + "\n" + BOUNCE,
                     PRIMARY.replace("gpuActorHits=3", "gpuActorHits=0") + "\n" + BOUNCE):
            with self.subTest(text=text), self.assertRaises(ValueError):
                audit(text, "query", "ray", True)

    def test_do_not_convert_unavailable_to_zero(self):
        report = gpu_samples(sample(0, None))
        self.assertIsNone(report["medianSceneGpuMs"])
        self.assertIsNone(report["maxSampledDeviceUsageBytes"])
        self.assertEqual(report["measuredScenes"], 0)

    def test_scene_sequence_not_present_count(self):
        report = gpu_samples("\n".join([sample(1, 3, 200), sample(1, 3, 220), sample(2, 5, 180)]))
        self.assertEqual(report["medianSceneGpuMs"], 4)
        self.assertEqual(report["measuredScenes"], 2)
        self.assertEqual(report["maxSampledDeviceUsageBytes"], 220)


if __name__ == "__main__":
    unittest.main()
