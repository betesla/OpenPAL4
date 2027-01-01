import copy
import unittest
import viewport

class DockTests(unittest.TestCase):
    def document(self):
        return {'pages': {name: [[item[0], '', item[1].copy(), {}], ['child', item[0], [2, 3, 4, 5, 0, 0], {}]] for name,item in viewport.DOCKS.items()}}
    def test_conversion_credits_roundtrip(self):
        import json
        name='example.viewport'
        doc=dict(id=name,version='1.0.0',author='original',name='UI')
        item=dict(doc,sha256='1'*64,sourceKey='2'*128)
        raw=viewport.canonical(doc)
        fixed=viewport.conversion_manifest(raw,name,item)
        self.assertEqual(viewport.conversion_manifest(fixed,name,item,undo=True),raw)
        changed=json.loads(fixed)
        for field in ('author','version','sha256','sourceKey','id'):
            bad=copy.deepcopy(changed)
            bad['origin'][field]+='x'
            with self.assertRaises(ValueError):
                viewport.conversion_manifest(viewport.canonical(bad),name,item,undo=True)
        with self.assertRaises(ValueError): viewport.conversion_manifest(raw,name,item,undo=True)
        with self.assertRaises(ValueError): viewport.conversion_manifest(fixed,name,item)
    def test_exact_both_and_roundtrip(self):
        original=self.document(); fixed=viewport.fix_docks(original)
        self.assertEqual(fixed['pages']['frametoolbar'][0][2][0],962)
        self.assertEqual(fixed['pages']['gameinfo'][0][2][0],959)
        self.assertEqual(viewport.fix_docks(fixed,undo=True),original)
        self.assertEqual(original,self.document())
    def test_unexpected_source_fails_closed(self):
        original=self.document(); original['pages']['frametoolbar'][0][2][0]+=1
        with self.assertRaises(ValueError): viewport.fix_docks(original)
    def test_converter_detects_only_already_right_docked_roots(self):
        self.assertTrue(viewport.right_docked((962,165,105,435)))
        self.assertTrue(viewport.right_docked((959,0,108,165)))
        self.assertFalse(viewport.right_docked((0,0,800,600)))
        self.assertFalse(viewport.right_docked((0,0,1067,600)))
        self.assertFalse(viewport.right_docked((700,0,105,435)))

if __name__=='__main__': unittest.main()
