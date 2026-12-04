import copy
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import json

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_travel_probe import check_travel, map_projection, wait_flight, map_arrival_tail


class TravelProbeTests(unittest.TestCase):
    def test_inactive_flight_storage_is_diagnostic_but_active_flight_is_compared(self):
        original = dict(selection=-1, buttons=[dict(state=1)], flight_bits={'0x23c': 123})
        native = copy.deepcopy(original)
        native['flight_bits']['0x23c'] = 456
        self.assertEqual(map_projection(original), map_projection(native))
        self.assertNotEqual(map_projection(original, True), map_projection(native, True))
        self.assertEqual(original['flight_bits']['0x23c'], 123)

    def test_navigation_and_button_outputs_are_always_compared(self):
        original = dict(navigation=[0, 1], buttons=[dict(state=1)], current=0,
                        marker=dict(position_udim_bits=[1, 2, 3, 4]))
        for key, value in [('navigation', [1, 0]), ('buttons', [dict(state=2)]),
                           ('current', 1), ('marker', dict(position_udim_bits=[1, 2, 3, 5]))]:
            native = dict(original, **{key: value})
            self.assertNotEqual(map_projection(original), map_projection(native))

    def test_arrival_tail_requires_both_detachment_and_selection_retirement(self):
        self.assertTrue(map_arrival_tail(dict(root=dict(attached=False), selection=-1)))
        self.assertFalse(map_arrival_tail(dict(root=dict(attached=False), selection=5)))
        self.assertFalse(map_arrival_tail(dict(root=dict(attached=True), selection=-1)))

    def test_existing_endpoint_rejected_without_observer_or_input(self):
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Session:
                root = Path(folder)
            (Session.root / 'entry.json').write_text('{}')
            with self.assertRaisesRegex(ValueError, 'endpoint exists'):
                check_travel(Session(), 'map', 'entry')

    def test_flight_transition_stops_credit_and_retains_actual_state(self):
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Pair:
                credit = 0
                def advance_frames(self, count):
                    self.credit += count
            class Session:
                root = Path(folder)
                pair = Pair()
                def save(self, label, value):
                    (self.root / (label + '.json')).write_text(json.dumps(value))
                def check(self, *args, **kwargs):
                    arrived = self.pair.credit == 10
                    return dict(frame_gate=dict(original=dict(completed=self.pair.credit))), {
                        'original': dict(current_entry_vtable_ida=0x84861c if arrived else 0x848664),
                        'native': dict(scripts=dict(loading_active=arrived))}
            session = Session()
            with patch('pal4_travel_probe.check_travel', return_value=dict(frame=0)) as observe:
                wait_flight(session, 100, 'flight')
            self.assertEqual(session.pair.credit, 10)
            self.assertEqual(observe.call_count, 1)
            self.assertEqual(json.loads((session.root / 'flight.json').read_text())['state'], 0x84861c)
            with self.assertRaisesRegex(ValueError, 'never replay'):
                wait_flight(session, 100, 'flight')

    def test_flight_timeout_keeps_pending_credit_and_blocks_replay(self):
        with tempfile.TemporaryDirectory(dir='H:/PAL4/objs') as folder:
            class Pair:
                def advance_frames(self, count):
                    raise TimeoutError('same request remains pending')
            class Session:
                root = Path(folder)
                pair = Pair()
                def save(self, label, value):
                    (self.root / (label + '.json')).write_text(json.dumps(value))
                def check(self, *args, **kwargs):
                    return {}, {'original': dict(current_entry_vtable_ida=0x848664)}
            session = Session()
            with patch('pal4_travel_probe.check_travel', return_value=dict(frame=0)):
                with self.assertRaises(TimeoutError):
                    wait_flight(session, 100, 'flight')
            self.assertEqual(json.loads((session.root / 'flight.json').read_text())['pending_credit'], 10)
            with self.assertRaisesRegex(ValueError, 'never replay'):
                wait_flight(session, 100, 'flight')


if __name__ == '__main__':
    unittest.main()
