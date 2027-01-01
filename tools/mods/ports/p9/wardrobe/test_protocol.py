import json,hashlib,tempfile,unittest,sys
from pathlib import Path
from contextlib import nullcontext
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'manager'))
from wardrobe import authorize
from manager import ManagerError
class Host:
 def __init__(self,root):
  self.root=root;data=b'fixture';self.sha=hashlib.sha256(data).hexdigest();(root/'store').mkdir();(root/'store'/(self.sha+'.p4mod')).write_bytes(data)
 def _writer(self):return nullcontext()
 def _state(self):return {'installed':{'p9.fixture':{'sha256':self.sha,'key':'a'*64}}}
 def _call(self,*args):return {'id':'p9.fixture','digest':self.sha,'resources':{'actors/palactor/101/101.dff':'content/a','actors/palactor/101/a.png':'content/b'}}
class Protocol(unittest.TestCase):
 def test_accumulation_and_actor_boundary(self):
  with tempfile.TemporaryDirectory() as d:
   base=Path(d);host=Host(base);root=base/'run';root.mkdir();(root/'profile.json').write_text('{}');(root/'profile.lock').write_text('{}')
   one='actors/palactor/101/101.dff';two='actors/palactor/101/a.png'
   authorize(host,root,'p9.fixture','101','body',[one]);second=authorize(host,root,'p9.fixture','101','head',[two])
   current=json.loads((root/'wardrobe/active.json').read_text());self.assertEqual(current['revision'],second['revision'])
   spec=json.loads((root/'wardrobe/revisions'/second['revision']/'grant.json').read_text());self.assertEqual({x['resource'] for x in spec['selections']},{one,two})
   for actor,key in [('102',one),('101',two)]:
    with self.assertRaises(ManagerError):authorize(host,root,'p9.fixture',actor,'other',[key])
   self.assertEqual(json.loads((root/'wardrobe/active.json').read_text()),current)
if __name__=='__main__':unittest.main()
