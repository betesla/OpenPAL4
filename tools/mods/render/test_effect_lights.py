import json
import unittest
from effect_lights import verify_rows

class EvidenceTests(unittest.TestCase):
    def pair(self,**change):
        a=dict(dialog="10",epoch=3,slot=2,object="orb",kind="particle",cast=True,
               combat=True,position=[0,0,0],lamp=[0,0,0],root=[0,0,0],seconds=0,tick=4,power=.5)
        b=dict(a,seconds=.05,tick=7,power=.8,position=[0,1,0],lamp=[0,1,0])
        b.update(change)
        return "\n".join("points anchor "+json.dumps(x) for x in (a,b))
    def test_one_lifetime(self):
        result=verify_rows(self.pair(),True,True,True,True)
        self.assertEqual(result["movement"],1)
    def test_no_control_substitution(self):
        for change in (dict(dialog="11"),dict(epoch=4),dict(slot=3),dict(cast=False),
                       dict(kind="strip"),dict(seconds=0),dict(tick=2),dict(lamp=[2,0,0]),
                       dict(root=[0,1,0]),dict(combat=False),dict(position=[0,0,0],lamp=[0,0,0])):
            with self.subTest(change=change),self.assertRaises(ValueError):
                verify_rows(self.pair(**change),True,True,True,True)
        with self.assertRaises(ValueError):
            verify_rows("points source combat=1 count=1 cast=1")
if __name__=="__main__":unittest.main()
