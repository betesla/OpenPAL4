import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pal4_compare_mainline import checked_steps, current_story_route, dialogues, talk_plan, wait_world, require_event_ready, advance_story_wait, literal_dialogue, acknowledge_text


class MainlineTests(unittest.TestCase):
    def test_explicit_event_record_scene_preserves_active_unique_world_filter(self):
        from pal4_compare_mainline import select_active_event
        event = dict(world='M01', scene='1', function='func1004', active=1, vertices=[[0, 0, 0]])
        navigation = dict(events=[event])
        with self.assertRaises(ValueError):
            select_active_event(navigation, 'M01', '3', 'func1004')
        self.assertIs(select_active_event(navigation, 'M01', '3', 'func1004', '1'), event)
        for replacement in [dict(event, active=0), dict(event, world='Q01')]:
            with self.assertRaises(ValueError):
                select_active_event(dict(events=[replacement]), 'M01', '3', 'func1004', '1')
        with self.assertRaises(ValueError):
            select_active_event(dict(events=[event, dict(event)]), 'M01', '3', 'func1004', '1')

    def test_unnumbered_input_requires_completed_anchor_and_unchanged_source(self):
        from unittest.mock import patch
        class Session:
            root=self.root
            def save(self,name,value):
                (self.root/(name+'.json')).write_text(json.dumps(value),encoding='utf-8')
        session=Session()
        contract=dict(after=10,before=12,text='停顿',caption_id='',line=2,marker='test-line-2',sha256='first')
        for phase in (None, 'prepared'):
            if phase:session.save('acknowledge-10',dict(phase=phase))
            with self.assertRaisesRegex(ValueError,'completed prior'):
                literal_dialogue(session,self.script,contract,False)
        session.save('acknowledge-10',dict(phase='completed'))
        with patch('pal4_compare_mainline.dialogues') as observe:
            literal_dialogue(session,self.script,contract,False)
            self.assertEqual(observe.call_args.kwargs['literal']['caption_id'],'')
        with self.assertRaisesRegex(ValueError,'observe the actual'):
            literal_dialogue(session,self.script,contract,True)
        session.save('unnumbered-observe-10-12',dict(phase='complete'))
        with patch('pal4_compare_mainline.acknowledge_text') as acknowledge:
            literal_dialogue(session,self.script,contract,True)
            self.assertEqual(acknowledge.call_args.args[2],'unnumbered-ack-10-12')
        with self.assertRaisesRegex(ValueError,'source contract changed'):
            literal_dialogue(session,self.script,dict(contract,sha256='changed'),True)
        session.save('caption-12',{})
        with self.assertRaisesRegex(ValueError,'unobserved next'):
            literal_dialogue(session,self.script,contract,True)

    def test_text_acknowledgement_rejects_mismatch_and_never_replays(self):
        class Pair:
            identities=dict(native=dict(pid=1))
            inputs=0
            def dialogue(self,edit):return dict(ready=True,same_page_state=True,sides={s:dict(text='wrong',need_change_page=False) for s in ('original','native')})
            def advance_dialogue(self,edit):self.inputs+=1
        class Session:
            root=self.root
            pair=Pair()
            def check(self,*args,**kwargs):return {},{}
        from unittest.mock import patch
        session=Session()
        with patch('pal4_compare_mainline.find_native_dialogue',return_value=1):
            with self.assertRaisesRegex(ValueError,'not ready'):
                acknowledge_text(session,'expected','literal-ack',{})
        self.assertEqual(session.pair.inputs,0)
        (self.root/'literal-ack.json').write_text('{"phase":"prepared"}',encoding='utf-8')
        with self.assertRaisesRegex(ValueError,'never replay'):
            acknowledge_text(session,'expected','literal-ack',{})

    def test_story_wait_stops_at_actual_combat_but_not_cached_combat_phase(self):
        class Pair:
            credits=0
            def advance_frames(self, count):self.credits+=count
        class Session:
            pair=Pair()
            selected=0x849480
            def check(self,*args,**kwargs):
                return {},dict(original=dict(current_entry_vtable_ida=self.selected))
        session=Session()
        with self.assertRaisesRegex(RuntimeError,'actual Combat boundary'):
            advance_story_wait(session,30)
        self.assertEqual(session.pair.credits,0)
        session.selected=0x848604 # Loading; an old cached combat phase is irrelevant.
        advance_story_wait(session,30)
        self.assertEqual(session.pair.credits,30)

    def test_event_cannot_borrow_pending_entry_context_as_trigger_evidence(self):
        scripts=dict(world='M17',scene='5',contexts=[],pending_scene=False,fade_active=False)
        snapshot=dict(world_state_active=dict(original=True,native=True))
        documents=dict(original=dict(control_enabled=1,current_entry_vtable_ida=0),native=dict(control_enabled=1,scripts=scripts))
        require_event_ready(snapshot,documents,'M17','5')
        for key,value in [('contexts',[dict(status=2)]),('pending_scene',True),('fade_active',True),('scene','2')]:
            previous=scripts[key];scripts[key]=value
            with self.subTest(key=key):
                with self.assertRaisesRegex(ValueError,'idle ready Scene'):
                    require_event_ready(snapshot,documents,'M17','5')
            scripts[key]=previous
    def test_world_checkpoint_waits_for_fade_and_script_retirement(self):
        for blocker in ['fade', 'context']:
            with self.subTest(blocker=blocker):
                class Pair:
                    credits = 0
                    def advance_frames(self, count):
                        self.credits += count
                class Session:
                    root = self.root
                    pair = Pair()
                    saved = []
                    def check(self, label, **kwargs):
                        blocked = self.pair.credits == 0
                        scripts = dict(world='Q11', scene='Q11W', global_variables=[130501],
                            fade_active=blocked and blocker=='fade',
                            contexts=[dict(status=2 if blocked and blocker=='context' else 0)])
                        return dict(world_state_active=dict(original=True,native=True),
                                    frame_gate=dict(original=dict(completed=self.pair.credits))), {
                            'original': dict(control_enabled=1,scripts=dict(global_variables=[130501])),
                            'native': dict(control_enabled=1,scripts=scripts)}
                    def controlled_input(self, label):
                        self.saved.append(label)
                session = Session()
                wait_world(session,'Q11','Q11W',130501,1,10,'ready-'+blocker)
                self.assertEqual(session.pair.credits,10)
                self.assertEqual(session.saved,['ready-'+blocker+'-random-input'])

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix='mainline-test-', dir='H:/PAL4/objs')
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.script = self.root / 'script.cs'
        self.script.write_text('void f(){giTalk("甲","1");giTalk("乙","2");}', encoding='gbk')

    def test_plan_uses_original_caption_order(self):
        self.assertEqual(talk_plan(self.script, 1, 2), [('甲', 1), ('乙', 2)])
        self.script.write_text('giTalk("甲","2");giTalk("乙","1");', encoding='gbk')
        with self.assertRaises(ValueError):
            talk_plan(self.script, 1, 2)

    def test_current_story_route_requires_active_script_and_never_sends_input(self):
        from unittest.mock import patch
        class Pair:
            identities = dict(native=dict(pid=1))
            def dialogue(self, edit):
                return dict(sides={side: dict(text='甲') for side in ('original', 'native')})
        documents = dict(original=dict(control_enabled=0, current_entry_vtable_ida=0),
                        native=dict(control_enabled=0, scripts=dict(contexts=[dict(status=2)])))
        snapshot = dict(world_state_active=dict(original=True, native=True))
        class Session:
            pair = Pair()
            def check(self, *args, **kwargs):
                return snapshot, documents
        with patch('pal4_compare_mainline.find_native_dialogue', return_value=1) as find:
            self.assertEqual(current_story_route(Session(), self.script)['captions'], [1, 2])
            for target, key, value in [(snapshot['world_state_active'], 'original', False),
                    (documents['original'], 'current_entry_vtable_ida', 0x849480),
                    (documents['native'], 'control_enabled', 1),
                    (documents['native']['scripts'], 'contexts', [])]:
                previous = target[key]
                target[key] = value
                find.reset_mock()
                with self.assertRaisesRegex(ValueError, 'active locked Scene'):
                    current_story_route(Session(), self.script)
                find.assert_not_called()
                target[key] = previous

    def test_prepared_input_cannot_be_replayed_by_resume(self):
        (self.root / 'dialogues-1-2.json').write_text(json.dumps(
            dict(phase='running', rows=[dict(caption=1, input_phase='prepared')])))
        class Session:
            root = self.root
            def save(self, *args):
                raise AssertionError('resume must reject before any operation')
        with self.assertRaisesRegex(ValueError, 'prepared input'):
            dialogues(Session(), self.script, 1, 2, True)

    def test_invalid_credit_is_rejected_before_queries(self):
        class Pair:
            def advance_frames(self, *args):
                raise AssertionError('invalid credit reached game')
            def query_gate(self, *args):
                raise AssertionError('invalid credit reached observer')
        class Session:
            pair = Pair()
        session = Session()
        checked_steps(session)
        for count in [0, -1, 10001, 1.5, True]:
            with self.assertRaises(ValueError):
                session.pair.advance_frames(count)

    def test_fast_resume_rejects_pending_typing_input_before_any_query(self):
        (self.root / 'fast-forward-1-2.json').write_text(json.dumps(dict(
            phase='running', rows=[], pending_story_input='typing-1-8')))
        class Session:
            root = self.root
        with self.assertRaisesRegex(ValueError, 'prepared story input'):
            dialogues(Session(), self.script, 1, 2, True, True)

    def test_fast_forward_stops_before_acknowledging_target_caption(self):
        state = dict(ready=True, same_page_state=True,
                     sides={side: dict(text='甲', need_change_page=False,
                                      is_type_end=True) for side in ['original', 'native']})
        class Pair:
            identities = dict(native=dict(pid=1))
            def dialogue(self, edit):
                return state
            def advance_dialogue(self, edit):
                raise AssertionError('target caption must remain unacknowledged')
        class Session:
            root = self.root
            pair = Pair()
            def save(self, name, value):
                (self.root / (name + '.json')).write_text(json.dumps(value))
            def check(self, *args, **kwargs):
                return dict(frame_gate=dict(original=dict(completed=10)), request=1), {}
            def controlled_input(self, *args):
                pass
        from unittest.mock import patch
        with patch('pal4_compare_mainline.find_native_dialogue', return_value=1):
            dialogues(Session(), self.script, 1, 1, False, True)
        journal = json.loads((self.root / 'fast-forward-1-1.json').read_text())
        self.assertEqual(journal['phase'], 'complete')
        self.assertNotIn('input_phase', journal['rows'][-1])


if __name__ == '__main__':
    unittest.main()
