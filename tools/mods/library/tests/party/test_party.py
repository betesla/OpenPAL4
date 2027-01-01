"""Offline fixtures only: successful tests do not mean the player rendered these scenarios."""
import unittest
from copy import deepcopy
from drive import Inputs
import os, hashlib, json
from pathlib import Path
from fixture import PIN, ORIGINAL, sha, parse
from proof import DEMO, FOUR, check_stage, behaviour

ROOT=Path(__file__).resolve().parent
class Checks(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("PAL4_PRIVATE_FOUR_SLOT"), "no private 4-party slot")
    def test_private(self):
        role,offsets=parse((Path(os.environ["PAL4_PRIVATE_FOUR_SLOT"])).read_bytes(),4)
        self.assertEqual([x['id'] for x in role],[1001,1002,1003,1004])
        self.assertEqual(offsets,[20,24,28,13605,19256,24898])
        self.assertEqual(sha(Path(os.environ["PAL4_PRIVATE_FOUR_SLOT"])),FOUR)
        d=bytearray((Path(os.environ["PAL4_PRIVATE_FOUR_SLOT"])).read_bytes())
        for i in offsets:d[i]=0
        self.assertEqual(hashlib.sha256(d).hexdigest(),PIN)
        self.assertEqual(parse(d,1)[0],role)
        d[20]=1
        self.assertRaises(ValueError,parse,d,1)
    def test_stage(self):
        roster=[]
        for i,(_,level,hp,hmax,mp,mmax,rage) in enumerate(ORIGINAL):
            roster.append(dict(actor=3+i,record_id=1001+i,player=True,hp=hp,mp=mp,rage=rage,
                equipment_definitions=[3501,0,3586,0,0,0] if i==0 else [0]*6,equipment=[0]*6,
                stats=[hmax,5,mmax,12],animation='Z01',facet_state=1,turn_count=0,action_progress=14.1))
        roster.extend(dict(player=False,actor=i,hp=30,record_id=2501) for i in [1,2])
        first=dict(application_state_id=3,system_phase=1,actors=roster)
        second=deepcopy(first);second['system_phase']=4;second['control_actor']=3
        rows=[first,second]
        self.assertEqual(check_stage(rows,'four')['staged'],[1001,1002,1003,1004])
        self.assertRaises(ValueError,check_stage,rows,'three')
        for f in rows:f['actors'][3].update(facet_state=0,animation='',action_progress=0)
        self.assertEqual(check_stage(rows,'three')['staged'],[1001,1002,1003])
        self.assertRaises(ValueError,check_stage,rows,'four')
        first['actors'][1]['hp']=1
        self.assertRaises(ValueError,check_stage,rows,'three')
    def test_skip(self):
        steps='interaction combat prompt phase=1\ninteraction combat confirmed rank=4\ninteraction combat native victory rank=4\n'
        self.assertEqual(len(behaviour('skip',steps)['interaction']),3)
        for bad in ('',steps.replace('rank=4','rank=3'),steps+steps,steps.split('native')[0]):
            self.assertRaises(ValueError,behaviour,'skip',bad)
        self.assertRaises(ValueError,behaviour,'cancel',steps)
    def test_director(self):
        opened='battle.director open owner='+DEMO+' allies=4 enemies=2\n'
        body='battle.director event 角色 · 普攻 → 敌 10\nbattle.director motion target=0 clip=P3A hold=630\n'
        win='battle.director commit turns=8 rating=4 result=1\n'
        good=opened+body+win
        self.assertEqual(behaviour('timeline',good)['turns'],8)
        for bad in (opened,opened+win,good+win,good.replace('rating=4','rating=5'),good+'battle.framework rollback'):
            self.assertRaises(ValueError,behaviour,'timeline',bad)
        self.assertRaises(ValueError,behaviour,'restore',good)
    def test_inputs(self):
        def row(x):
            return json.dumps(dict(frame=45,system_phase=1,observation=x,application_state_id=3)).encode()
        import unittest.mock as mock
        sent=[]
        with mock.patch('pathlib.Path.open',mock.mock_open()):
            k=Inputs('cancel',ROOT)
            k.tick(row('target'),'',sent.append,1)
            k.tick(row('waiting'),'',sent.append,2)
            k.tick(row('waiting'),'interaction combat prompt phase=1',sent.append,3)
            k.tick(row('waiting'),'',sent.append,4)
            k.verify()
        self.assertEqual(sent,['Escape','Escape'])
if __name__=='__main__':unittest.main()
