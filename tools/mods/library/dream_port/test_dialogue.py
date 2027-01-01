import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent));from dialogue import upgrade_dialogue
class Upgrade(unittest.TestCase):
 def test_no_portrait_guess(self):
  src='A\n    const speaker=x.speaker.toLowerCase();\nunsafe portrait guess\n    return result;\nZ'
  x=upgrade_dialogue(src);self.assertNotIn('unsafe portrait guess',x);self.assertNotIn('x.speaker',x);self.assertIn('game-camera.pose.target',x);self.assertIn('yield:true',x);self.assertTrue(x.endswith('    return result;\nZ'))
 def test_unknown_source_rejected(self):
  with self.assertRaises(ValueError):upgrade_dialogue('unrelated')
if __name__=='__main__':unittest.main()
