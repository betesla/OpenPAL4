from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from pal4_battle_wait import wait_action_outcome


class Session:
    def __init__(self, phases):
        self.phases=iter(phases);self.last=3;self.credits=[];self.endpoints=[];self.pair=self
    def check(self,label,**kwargs):
        if label.endswith('-waiting'):self.last=next(self.phases,self.last)
        if kwargs.get('retain'):self.endpoints.append(label)
        return dict(combat=dict(phases=dict(original=self.last,native=self.last)),
            world_state_active=dict(original=False,native=False)),dict(original=dict(current_entry_vtable_ida=0x849480))
    def advance_frames(self,n):self.credits.append(n)
    def controlled_input(self,label):self.endpoints.append(label)


class BattleWaitTests(unittest.TestCase):
    def test_real_action_can_return_to_command_or_enter_victory(self):
        for terminal in (4,6):
            s=Session([3,3,terminal]);self.assertEqual(wait_action_outcome(s,'outcome',100),terminal)
            self.assertEqual(s.credits,[10,10]);self.assertEqual(s.endpoints,['outcome','outcome-random'])
    def test_exact_budget_is_not_exceeded_or_replayed(self):
        s=Session([3])
        with self.assertRaisesRegex(RuntimeError,'budget exhausted'):wait_action_outcome(s,'limited',13)
        self.assertEqual(s.credits,[10,3]);self.assertFalse(s.endpoints)
    def test_frame_timeout_leaves_request_unreplayed(self):
        s=Session([3])
        def pending(n):s.credits.append(n);raise TimeoutError('credit remains unresolved')
        s.advance_frames=pending
        with self.assertRaises(TimeoutError):wait_action_outcome(s,'pending',100)
        self.assertEqual(s.credits,[10]);self.assertFalse(s.endpoints)
    def test_cached_combat_phase_in_another_game_state_is_rejected(self):
        s=Session([4]);read=s.check
        def cached(label,**kwargs):
            snapshot,documents=read(label,**kwargs)
            documents['original']['current_entry_vtable_ida']=0
            return snapshot,documents
        s.check=cached
        with self.assertRaisesRegex(RuntimeError,'actual combat'):wait_action_outcome(s,'cached',100)
        self.assertEqual(s.credits,[]);self.assertFalse(s.endpoints)
    def test_invalid_budget_and_unexpected_phase_stop_before_credit(self):
        for budget in (0,10001,True,1.5):
            s=Session([3])
            with self.assertRaises(ValueError):wait_action_outcome(s,'invalid',budget)
            self.assertEqual(s.credits,[])
        s=Session([7])
        with self.assertRaisesRegex(RuntimeError,'unexpected'):wait_action_outcome(s,'ended',100)
        self.assertEqual(s.credits,[])


if __name__=='__main__':unittest.main()
