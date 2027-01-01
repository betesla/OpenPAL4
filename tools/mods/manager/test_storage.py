import contextlib,hashlib,tempfile,unittest
from pathlib import Path
from manager import Manager,ManagerError,atomic
from storage import report,estimate,collect
class Engine:
 def __init__(self,root):root.mkdir();self.branches=root/'branches';self.branches.mkdir()
 def _exclusive(self):return contextlib.nullcontext()
 def _state(self):return {'healthy':[],'pending':None}
class Tests(unittest.TestCase):
 def test_reference_union_and_corruption_is_not_garbage(self):
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp);m=Manager(root/'manager',root/'host');data=b'archive';sha=hashlib.sha256(data).hexdigest();(m.root/'store'/(sha+'.p4mod')).write_bytes(data)
   raw=b'a'*65536;block=hashlib.sha256(raw).hexdigest();m._blocks.path.mkdir();(m._blocks.path/block).write_bytes(raw)
   row={'sha256':sha,'key':'1'*64,'author':'a','version':'1.0.0'};installed={'a.mod':row}
   atomic(m.root/'state.json',{'authors':{},'installed':installed,'active':'candidate-'+'b'*32,'previous':None,'works':{'a.work':{'previous':{'installed':installed}}}})
   candidate=m.root/'generations'/('candidate-'+('b'*32));candidate.mkdir();atomic(candidate/'installed.json',installed)
   engine=Engine(root/'engine');branch=engine.branches/('a'*32);(branch/'mod-root/library').mkdir(parents=True)
   (branch/'mod-root/library/a.mod.p4mod').write_bytes(data)
   atomic(branch/'profile.lock',{'packages':{'a.mod':{'digest':sha}}});atomic(branch/'mod-root/trust.json',{'a.mod':'1'*64})
   m._call=lambda op,*args: {'id':'a.mod','digest':sha} if op=='inspect' else {block:len(raw)}
   result=report(m,engine);self.assertTrue(result['complete']);self.assertFalse(result['collectionAllowed'])
   self.assertEqual(set(result['archives'][sha]['scopes']),{'installed','work-rollback:a.work','generation:candidate-'+('b'*32),'engine:'+('a'*32)})
   self.assertEqual(result['blocks'][block]['health'],'verified')
   orphan=b'orphan';orphan_sha=hashlib.sha256(orphan).hexdigest();orphan_path=m.root/'store'/(orphan_sha+'.p4mod');orphan_path.write_bytes(orphan)
   pinned=b'pending';pinned_sha=hashlib.sha256(pinned).hexdigest();pinned_path=m.root/'store'/(pinned_sha+'.p4mod');pinned_path.write_bytes(pinned)
   atomic(m.root/'tasks/pending.json',{'sha256':pinned_sha,'state':'ready'})
   with self.assertRaises(ManagerError):collect(m,None)
   trial=m.root/'trials';trial.mkdir();(trial/'branch').mkdir()
   with self.assertRaises(ManagerError):collect(m,engine,dry_run=False)
   (trial/'branch').rmdir();trial.rmdir()
   stage=m.root/'generations/stage-pending';stage.mkdir()
   with self.assertRaises(ManagerError):collect(m,engine,dry_run=False)
   stage.rmdir()
   plan=collect(m,engine);self.assertEqual(plan['files'],1);self.assertTrue(orphan_path.exists())
   collect(m,engine,dry_run=False);self.assertFalse(orphan_path.exists());self.assertTrue(pinned_path.exists())
   self.assertTrue((m.root/'store'/(sha+'.p4mod')).exists());self.assertTrue((m._blocks.path/block).exists())

   self.assertEqual(estimate(m,100,{block:len(raw)})['blockReuseBytes'],len(raw))
   (m._blocks.path/block).write_bytes(b'x'*len(raw));result=report(m,engine)
   self.assertEqual(result['blocks'][block]['health'],'missing-or-corrupt');self.assertTrue((m._blocks.path/block).exists())
   self.assertEqual(estimate(m,100,{block:len(raw)})['blockMissingBytes'],len(raw))
   (m.root/'store'/(sha+'.p4mod')).unlink();result=report(m,engine)
   self.assertFalse(result['complete']);self.assertFalse(result['collectionAllowed'])
if __name__=='__main__':unittest.main()
