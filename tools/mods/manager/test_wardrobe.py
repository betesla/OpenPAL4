import json,tempfile,unittest,hashlib
from pathlib import Path
from contextlib import nullcontext
from wardrobe import authorize,revoke
from manager import ManagerError
class Fake:
 def __init__(self,root):
  self.root=root;data=b'signed-package';self.sha=hashlib.sha256(data).hexdigest();(root/'store').mkdir();(root/'store'/(self.sha+'.p4mod')).write_bytes(data)
 def _writer(self):return nullcontext()
 def _state(self):return {'installed':{'demo.test':{'sha256':self.sha,'key':'a'*64}}}
 def _call(self,*args):return {'id':'demo.test','digest':self.sha,'resources':{'actors/palactor/107/107.dff':'content/m.p4z'}}
class WardrobeTest(unittest.TestCase):
 def test_authorize_revoke_and_rejection(self):
  with tempfile.TemporaryDirectory() as d:
   base=Path(d);m=Fake(base);root=base/'runtime';root.mkdir()
   for f in ('profile.json','lock.json'):(root/f).write_text('{}')
   key='actors/palactor/107/107.dff';out=authorize(m,root,'demo.test','107','body',[key]);active=json.loads((root/'wardrobe/active.json').read_text())
   self.assertEqual(active['revision'],out['revision'])
   with self.assertRaises(ManagerError):authorize(m,root,'demo.test','107','body',['script/main.js'])
   self.assertEqual(json.loads((root/'wardrobe/active.json').read_text()),active)
   revoke(root);self.assertIsNone(json.loads((root/'wardrobe/active.json').read_text())['revision'])
 def test_exact_candidates_and_writer(self):
  from outfit_grants import collect, wardrobe_writer
  with tempfile.TemporaryDirectory() as d:
   base=Path(d);manager=Fake(base);root=base/'runtime';root.mkdir()
   for name in ('profile.json','profile.lock'):(root/name).write_text('{}')
   key='actors/palactor/107/107.dff'
   row=dict(package='demo.test',actor='107',signer='a'*64,digest=manager.sha,keys=[key])
   with self.assertRaises(ManagerError):collect(manager,root,[row])
   data=collect(manager,root,[row],confirmed=True)
   w=root/'wardrobe'; marker=w/'candidates.json';before=marker.read_bytes()
   folder=w/'candidate-revisions'/data['revision']
   self.assertEqual(json.loads((folder/'catalog.json').read_bytes())['candidates'],[row])
   self.assertFalse((w/'active.json').exists())
   with wardrobe_writer(root):
    with self.assertRaises(ManagerError):collect(manager,root,[row],confirmed=True)
   for invalid in (dict(row,signer='b'*64),dict(row,digest='f'*64),
                   dict(row,keys=[key,key]),dict(row,keys=[key.replace('.dff','_shadow.dff')])):
    with self.assertRaises(ManagerError):collect(manager,root,[invalid],confirmed=True)
   self.assertEqual(before,marker.read_bytes())
   revoke(root);self.assertFalse(marker.exists())
if __name__=='__main__':unittest.main()
