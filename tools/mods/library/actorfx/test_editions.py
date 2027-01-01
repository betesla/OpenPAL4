import hashlib,json,struct,tempfile,unittest,zlib
from pathlib import Path
from editions import content_hash,safe_file,editions
from prepare import capabilities,IDS

class AuthoredProjectsTest(unittest.TestCase):
 def test_stream_corruption_and_traversal(self):
  with tempfile.TemporaryDirectory() as d:
   r=Path(d);p=r/'project';(p/'content').mkdir(parents=True);store=r/'store';store.mkdir()
   payload=b'signed actor resource';digest=hashlib.sha256(payload).hexdigest();(store/digest).write_bytes(payload)
   (p/'content/a.json').write_text(json.dumps({'schema':1,'size':len(payload),'chunkSize':4<<20,'chunks':[digest]}))
   self.assertEqual(content_hash(p,store,'stream/a','content/a.json'),digest)
   (store/digest).write_bytes(b'X'*len(payload))
   with self.assertRaises(ValueError):content_hash(p,store,'stream/a','content/a.json')
   with self.assertRaises(ValueError):safe_file(p,'content/../bad')
 def test_actor_exact_size_and_trailing_data(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'content').mkdir();raw=b'vertex';f=p/'content/a.p4z';f.write_bytes(struct.pack('<4sI',b'P4Z1',len(raw))+zlib.compress(raw))
   self.assertEqual(content_hash(p,p,'actors/palactor/1/1.dff','content/a.p4z'),hashlib.sha256(raw).hexdigest())
   f.write_bytes(f.read_bytes()+b'junk')
   with self.assertRaises(ValueError):content_hash(p,p,'actors/palactor/1/1.dff','content/a.p4z')
 def test_runtime_capability_contract(self):
  self.assertEqual(capabilities(IDS[3],True),['vk.resource.overlay@1','vk.actorfx.skin@1'])
  self.assertEqual(capabilities(IDS[4],True),['vk.resource.overlay@1','vk.actorfx.cloth@1'])
  self.assertEqual(capabilities(IDS[1],True),['vk.resource.overlay@1','vk.actorfx.cloth@1','vk.actorfx.skin@1'])
  self.assertEqual(capabilities(IDS[3],False),['vk.resource.overlay@1'])
 def test_registry_mismatch_fails_before_reading_archive(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'store').mkdir();name='beifeng7p.lm107_core';fields={'name':'name','version':'0.2.3','author':'author','sha256':'a','feed':'f','sourceKey':'k'}
   (p/'receipt.json').write_text(json.dumps({'schema':1,'source':{name:fields}}))
   wrong=dict(fields,sha256='b')
   with self.assertRaisesRegex(ValueError,'registry mismatch'):list(editions(p,{name:wrong}))
class TextureBudget(unittest.TestCase):
 def test_repair_requires_exact_source_and_target(self):
  from editions import apply_repair,TEXTURE_BUDGET
  expected={}
  rows=[]
  for (owner,key),(old,new) in sorted(TEXTURE_BUDGET.items()):
   expected.setdefault(owner,{})[key]=old
   rows.append(dict(id=owner,key=key,sourceSha256=old,outputSha256=new))
  self.assertEqual(len(rows),3)
  receipt=dict(schema=1,algorithm="private-2k-linear-srgb-premultiplied-lanczos",textures=rows)
  for malformed in (rows[:2],rows+[rows[0]],[dict(rows[0],outputSha256='0'*64),*rows[1:]]):
   with self.assertRaises(ValueError):apply_repair(expected,dict(receipt,textures=malformed))
  apply_repair(expected,receipt)
  for row in rows:self.assertEqual(expected[row["id"]][row["key"]],row["outputSha256"])
  with self.assertRaises(ValueError):apply_repair(expected,receipt)

if __name__=='__main__':unittest.main()
