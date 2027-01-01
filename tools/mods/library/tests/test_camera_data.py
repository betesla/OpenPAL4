import json,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class CameraData(unittest.TestCase):
 def test_author_identity_and_bounded_assets(self):
  for identity,author,source in [('aither.camera_drag','Aither','0.5.18'),('beifeng7p.cinelens','北风7P','0.2.1')]:
   root=ROOT/identity;m=json.loads((root/'mod.json').read_text(encoding='utf8'))
   self.assertEqual((m['id'],m['author'],m['origin']['version']),(identity,author,source))
   for relative in m['resources'].values():self.assertTrue((root/relative).is_file())
 def test_director_tracks(self):
  doc=json.loads((ROOT/'beifeng7p.cinelens/content/director.json').read_text(encoding='utf8'))
  self.assertEqual([p['name'] for p in doc['presets']],['全身','肖像','肩领','腰饰','下摆','背饰','鞋履','发饰','半身'])
  self.assertEqual([len(t) for t in doc['tracks']],[10,24,4])
  for track in doc['tracks']:
   for beat in track:
    self.assertTrue(.05<=beat['seconds']<=120)
    for shot in (beat['from'],beat['to']):self.assertEqual(len(shot),7);self.assertTrue(shot[3]>0 and shot[4]>0)
if __name__=='__main__':unittest.main()
