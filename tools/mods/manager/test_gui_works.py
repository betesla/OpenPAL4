import unittest
from gui import family_profile, work_nodes
class GuiLogic(unittest.TestCase):
    def test_group_collapsed_model_and_partial_state(self):
        groups={'a':{'current':{'version':'1.0.0','packages':[{'id':'x'},{'id':'y'}]}}}
        rows,members=work_nodes(groups,{'x'});self.assertEqual(rows,[('a','1.0.0','状态异常')]);self.assertEqual(members,{'x':'a','y':'a'})
        groups['b']=groups['a']
        with self.assertRaises(ValueError):work_nodes(groups,set())
    def test_choice_clears_only_family_overrides(self):
        prior={'resources':{'actors/106/a':'old','ui/title':'other'},'enabled':['a']}
        result=family_profile(prior,{'actors/106/':'a','actors/107/':'b'},'swim')
        self.assertEqual(result['resourceFamilies'],{'actors/106/':'swim','actors/107/':'swim'})
        self.assertEqual(result['resources'],{'ui/title':'other'});self.assertIn('actors/106/a',prior['resources'])
if __name__=='__main__':unittest.main()
