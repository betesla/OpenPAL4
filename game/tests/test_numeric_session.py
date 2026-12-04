import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_numeric_session import battle_differences, battle_selected, float_bits, actor_transforms, read_combat_models, gob_transforms, scene_player_transforms


class NumericSessionTests(unittest.TestCase):
    def test_scene_players_detect_nonleader_yaw_without_comparing_model_addresses(self):
        memory = bytearray(12000)
        party = 100
        actor = party + 3 * 2836
        struct.pack_into('<I', memory, actor + 372, 1234)
        struct.pack_into('<9I', memory, actor + 160, *range(9))
        read = lambda a, n: bytes(memory[a:a+n])
        before = scene_player_transforms(read, party)
        self.assertEqual(len(before), 4)
        self.assertNotIn('transform_words', before[0])
        self.assertEqual(before[3]['transform_words'], list(range(9)))
        struct.pack_into('<I', memory, actor + 372, 5678)
        self.assertEqual(before, scene_player_transforms(read, party))
        struct.pack_into('<I', memory, actor + 164, 118)
        self.assertNotEqual(before, scene_player_transforms(read, party))
        struct.pack_into('<I', memory, actor + 372, 0)
        self.assertFalse(scene_player_transforms(read, party)[3]['model_present'])
        for address in (0, -1, 0x100000000, True):
            with self.assertRaises(ValueError):
                scene_player_transforms(read, address)

    def test_selected_battle_is_distinct_from_inactive_cached_phase(self):
        self.assertFalse(battle_selected(dict(original=dict(current_entry_vtable_ida=0x848604))))
        self.assertTrue(battle_selected(dict(original=dict(current_entry_vtable_ida=0x849480))))
    def battle(self):
        skill = dict(equal=True, foreign_context_identity_unverified=False)
        actor = dict(native_id=1004, roster='players', index=0,
                     fields=dict(action_progress=dict(original=0.1, native=0.100000001, equal=False)),
                     timed_skills=skill.copy(), permanent_skills=skill.copy())
        snapshot = dict(combat=dict(phases=dict(original=4, native=4),
                                   modes=dict(original=0, native=0), actors=[actor]))
        original = dict(id=1004, position=[0.1, 0, 0], direction=[0, 0, 0])
        native = dict(id=1004, player=True, position=[0.100000001, 0, 0], direction=[0, 0, 0])
        documents = dict(original=dict(combat=dict(players=[original])),
                         native=dict(combat=dict(actors=[native])))
        return snapshot, documents

    def test_same_float32_with_different_json_decimals(self):
        snapshot, documents = self.battle()
        self.assertEqual(float_bits(0.1), float_bits(0.100000001))
        self.assertEqual(battle_differences(snapshot, documents), [])
        documents['native']['combat']['actors'][0]['position'][0] = 0.100001
        self.assertEqual(battle_differences(snapshot, documents)[0]['field'], 'position')

    def test_unresolved_skill_and_phase_are_rejected(self):
        snapshot, documents = self.battle()
        snapshot['combat']['actors'][0]['timed_skills']['foreign_context_identity_unverified'] = True
        self.assertEqual(battle_differences(snapshot, documents)[0]['field'], 'timed_skills')
        snapshot['combat']['phases']['native'] = 5
        self.assertIn('phases', battle_differences(snapshot, documents)[0])

    def test_real_reserve_model_absence_does_not_compare_placeholder_pose(self):
        snapshot, documents = self.battle()
        original = documents['original']['combat']['players'][0]
        original['model'] = 0
        del original['position']; del original['direction']
        native = documents['native']['combat']['actors'][0]
        native['address'] = 1000
        reads = []
        def read(address, size):
            reads.append((address, size))
            return struct.pack('<I', 0)
        documents['native']['combat']['actors'] = read_combat_models(read, [native])
        self.assertEqual(reads, [(1808, 4)])
        self.assertNotIn('position', documents['native']['combat']['actors'][0])
        self.assertEqual(battle_differences(snapshot, documents), [])
        snapshot['combat']['actors'][0]['fields']['current_hp_sp_mp'] = dict(
            original=[1, 2, 3], native=[4, 2, 3], equal=False)
        self.assertEqual(battle_differences(snapshot, documents)[0]['field'], 'current_hp_sp_mp')

    def test_model_mismatch_missing_metadata_and_missing_active_pose_are_rejected(self):
        for left, right in [(0, 1), (1, 0)]:
            snapshot, documents = self.battle()
            documents['original']['combat']['players'][0]['model'] = left
            documents['native']['combat']['actors'][0]['model'] = right
            self.assertEqual(battle_differences(snapshot, documents)[0]['field'], 'model_presence')
        snapshot, documents = self.battle()
        documents['original']['combat']['players'][0]['model'] = 0
        self.assertEqual(battle_differences(snapshot, documents)[0]['field'], 'model_presence_unverified')
        documents['original']['combat']['players'][0]['model'] = 1
        documents['native']['combat']['actors'][0]['model'] = 2
        del documents['original']['combat']['players'][0]['position']
        self.assertEqual(battle_differences(snapshot, documents)[0]['field'], 'position_missing')

    def test_loaded_model_retains_actual_pose_and_rejects_foreign_address(self):
        actor = dict(address=1000, id=1004, player=True, position=[1, 2, 3], direction=[4, 5, 6])
        result = read_combat_models(lambda a, n: struct.pack('<I', 4321), [actor])
        self.assertEqual(result[0]['model'], 4321)
        self.assertEqual(result[0]['position'], [1, 2, 3])
        for address in [0, -1, 0x100000000]:
            with self.assertRaises(ValueError):
                read_combat_models(lambda a, n: b'', [dict(actor, address=address)])

    def monster_memory(self):
        memory = bytearray(4096)
        struct.pack_into('<I', memory, 100 + 0x2c, 200)
        struct.pack_into('<I', memory, 100 + 0x34, 1)
        struct.pack_into('<I', memory, 204, 300)
        struct.pack_into('<3I', memory, 300, 200, 200, 200)
        struct.pack_into('<2I', memory, 316, 500, 4)
        memory[500:504] = b'wolf'
        struct.pack_into('<I', memory, 328, 600)
        struct.pack_into('<72I', memory, 600, *range(72))
        return memory

    def test_monster_projection_uses_key_and_actual_transform_words(self):
        memory = self.monster_memory()
        result = actor_transforms(lambda a, n: bytes(memory[a:a+n]), 100)
        self.assertEqual(result, [dict(name='wolf', transform_words=list(range(40, 49)) + list(range(52, 56)))])
        owned = actor_transforms(lambda a, n: bytes(memory[a:a+n]), 100, include_addresses=True)
        self.assertEqual(owned[0]['address'], 600)
        self.assertNotIn('address', result[0])

    def test_gob_bindings_retain_owner_and_reject_bad_script_storage(self):
        from pal4_gob_probe import read_gob_bindings
        memory = self.monster_memory()
        struct.pack_into('<I', memory, 104, 200)
        struct.pack_into('<I', memory, 112, 1)
        struct.pack_into('<I', memory, 116, 0x849314)
        # The shared nil node has self links; it is never a real object.
        struct.pack_into('<3I', memory, 200, 200, 300, 200)
        struct.pack_into('<3I', memory, 600 + 0x178, 1500, 8, 9)
        memory[1500:1509] = b'func1001\0'
        read = lambda a, n: bytes(memory[a:a+n])
        row = read_gob_bindings(read, 100)[0]
        self.assertEqual((row['name'], row['address'], row['script']), ('wolf', 600, 'func1001'))
        struct.pack_into('<I', memory, 600 + 0x180, 8)
        with self.assertRaises(ValueError):
            read_gob_bindings(read, 100)

    def test_gob_embedded_tree_uses_its_own_header_offset(self):
        memory = self.monster_memory()
        struct.pack_into('<I', memory, 100 + 4, 200)
        struct.pack_into('<I', memory, 100 + 12, 1)
        struct.pack_into('<I', memory, 100 + 0x2c, 0)
        result = actor_transforms(lambda a, n: bytes(memory[a:a+n]), 100, tree_offset=0)
        self.assertEqual(result[0]['name'], 'wolf')
        self.assertEqual(result[0]['transform_words'][:9], list(range(40, 49)))

    def test_monster_cycle_and_missing_entries_are_rejected(self):
        for change in ['cycle', 'count']:
            memory = self.monster_memory()
            if change == 'cycle':
                struct.pack_into('<I', memory, 300, 300)
            else:
                struct.pack_into('<I', memory, 100 + 0x34, 2)
            with self.assertRaises((ValueError, RuntimeError)):
                actor_transforms(lambda a, n: bytes(memory[a:a+n]), 100)

    def test_gob_projection_checks_owner_and_only_compares_actual_transform(self):
        memory = self.monster_memory()
        struct.pack_into('<I', memory, 104, 200)
        struct.pack_into('<I', memory, 112, 1)
        struct.pack_into('<I', memory, 116, 0x849314)
        read = lambda a, n: bytes(memory[a:a+n])
        expected = gob_transforms(read, 100)
        self.assertEqual(expected, [dict(name='wolf', transform_words=list(range(40, 49)))])
        struct.pack_into('<I', memory, 600 + 52*4, 0xffffffff)
        self.assertEqual(gob_transforms(read, 100), expected)
        struct.pack_into('<I', memory, 600 + 40*4, 123)
        self.assertNotEqual(gob_transforms(read, 100), expected)
        struct.pack_into('<I', memory, 116, 0)
        with self.assertRaisesRegex(ValueError, 'identity'):
            gob_transforms(read, 100)


if __name__ == '__main__':
    unittest.main()
