import struct
import sys
import unittest
from argparse import Namespace
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from read_pal4_original_actor import read_actor_pose, sample_actor, OriginalActorSampler


class OriginalSamplerTests(unittest.TestCase):
    def test_reused_transport_does_not_reuse_sample_cache(self):
        class Reader:
            module_base = 0x400000
            def __init__(self):
                self.pose_reads = 0
                self.pose = struct.pack('<6f', 1, 2, 3, 4, 5, 6)
            def read(self, address, size, ida=False):
                if address == 0x2000 + 160:
                    self.pose_reads += 1
                    return self.pose
                words = {0x8e4174: 0x1000, 0x1004: 0x2000,
                         0x90f124: 0x3000, 0x3030: 0x4000, 0x4000: 0x5000}
                return struct.pack('<I', words[address]) if address in words else bytes(size)
        reader = Reader()
        args = Namespace(pid=1, cli='unused', direct_read=True, combat=False,
                         party=False, random_state=False, materials=False, npc=None, gob=None)
        with patch('read_pal4_original_actor.subprocess.check_output', side_effect=AssertionError('unexpected CLI')):
            a = sample_actor(args, reader)
            reader.pose = struct.pack('<6f', 1, 2, 3, 7, 8, 9)
            b = sample_actor(args, reader)
        self.assertEqual(a['position'], [4, 5, 6])
        self.assertEqual(b['position'], [7, 8, 9])
        self.assertEqual(reader.pose_reads, 2)

    def test_sampler_resolves_module_once_but_samples_each_time(self):
        from unittest.mock import Mock
        reader = Mock(module_base=0x400000)
        reader.read.return_value = b'MZ'
        with patch('pal4_process_reader.ProcessReader', return_value=reader), \
             patch('read_pal4_original_actor.subprocess.check_output', return_value='main_module_base=0x400000\n') as state, \
             patch('read_pal4_original_actor.sample_actor', side_effect=[{'frame': 1}, {'frame': 2}]) as sample:
            sampler = OriginalActorSampler(123, 'cli.exe')
            self.assertEqual(sampler.sample(), {'frame': 1})
            self.assertEqual(sampler.sample(), {'frame': 2})
            sampler.close()
            self.assertEqual(state.call_count, 1)
            self.assertEqual(sample.call_count, 2)
            reader.close.assert_called_once()
            reader.read.return_value = b'XX'
            with self.assertRaisesRegex(RuntimeError, 'mapping'):
                sampler.sample()


class OriginalActorPoseTests(unittest.TestCase):
    def test_logo_without_actor_never_reads_a_fake_pose(self):
        def read(address, size):
            self.fail('absent actor must not be dereferenced')
        self.assertIsNone(read_actor_pose(read, 0, 0x849498))

    def test_scene_and_unknown_state_still_require_an_actor(self):
        for entry in (0, 0x848604, 0x849480):
            with self.assertRaisesRegex(RuntimeError, 'outside Logo'):
                read_actor_pose(lambda a, n: self.fail('invalid dereference'), 0, entry)

    def test_present_actor_uses_actual_pose_even_in_logo(self):
        calls = []
        def read(address, size):
            calls.append((address, size))
            return struct.pack('<6f', 1, 2, 3, 4, 5, 6)
        self.assertEqual(read_actor_pose(read, 0x1000, 0x849498), (1, 2, 3, 4, 5, 6))
        self.assertEqual(calls, [(0x10a0, 24)])


if __name__ == '__main__':
    unittest.main()
