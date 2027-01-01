import json,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from recredit import recredit,members
class Credits(unittest.TestCase):
 def test_preserves_and_distinguishes_source(self):
  old={'id':'beifeng7p.swordflight','version':'1.2.0','resources':{'view/modal':'content/a'},'requires':{'packages':{'pal4.base':'^1.0.0'}}}
  work={'sourceVersion':'1.1.3','portSourceVersion':'1.1.0'}
  origin={'id':'beifeng7p.swordflight','version':'1.1.3','author':'北风7P','name':'御剑','feed':'x','sha256':'f'*64,'sourceKey':'a'*64}
  new=recredit(old,work,origin)
  self.assertEqual(new['origin']['version'],'1.1.3');self.assertEqual(new['legacyPortSourceVersion'],'1.1.0')
  for k in old:self.assertEqual(old[k],new[k])
  self.assertNotIn('author',old)
  with self.assertRaises(ValueError):recredit(new,work,origin)
 def test_bad_archive_rejected(self):
  for bad in (b'',b'P4MOD1\r\n'+b'\xff'*70):
   with self.assertRaises(ValueError):members(bad)
if __name__=='__main__':unittest.main()
