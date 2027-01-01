import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import dependency_options

class DependencyChoices(unittest.TestCase):
 def setUp(self): self.p={'base':'core.base','enabled':['author.app'],'settings':{'author.app':{'x':1}}}
 def diag(self,code,field): return {'cause':{'code':code,'field':field}}
 def test_package_and_immutability(self):
  c={'lib.one':{'version':'1'}}; opts=dependency_options(self.p,self.diag('dependency.missing','requires.packages.lib.one'),c,{})
  self.assertEqual(opts[0]['profile']['enabled'],['author.app','lib.one']);self.assertEqual(self.p['enabled'],['author.app'])
 def test_provider_choices_and_active_exclusion(self):
  c={'lib.b':{'provides':{'x.api':{'version':'2'}}},'lib.a':{'provides':{'x.api':{'version':'1'}}},'author.app':{'provides':{'x.api':{}}}}
  opts=dependency_options(self.p,self.diag('provider.missing','requires.interfaces.x.api'),c,{})
  self.assertEqual([x['profile']['enabled'][-1] for x in opts],['lib.a','lib.b'])
 def test_work_is_whole_and_deduplicated(self):
  w={'id':'w','name':'服装','members':['lib.a','lib.b'],'families':[]}; m=lambda:{'work':w,'provides':{'x.api':{}}}
  opts=dependency_options(self.p,self.diag('provider.missing','requires.interfaces.x.api'),{'lib.a':m(),'lib.b':m()},{'w':{'current':{'packages':[{'id':'lib.a'},{'id':'lib.b'}]}}})
  self.assertEqual(len(opts),1);self.assertEqual(opts[0]['profile']['enabled'][-2:],['lib.a','lib.b'])
 def test_incomplete_unavailable_and_no_assumed_version(self):
  w={'id':'w','members':['lib.a','lib.b']};c={'lib.a':{'work':w,'provides':{'x.api':{'version':'0'}}}}
  self.assertEqual(dependency_options(self.p,self.diag('provider.missing','requires.interfaces.x.api'),c,{'w':{'current':{'packages':[{'id':'lib.a'},{'id':'lib.b'}]}}}),[])
  self.assertEqual(dependency_options(self.p,self.diag('dependency.version','requires.packages.lib.a'),c,{}),[])
  self.assertEqual(dependency_options(self.p,self.diag('provider.missing','requires.interfaces.x.api'),{},{}),[])
 def test_cycle_is_left_for_native_plan(self):
  c={'lib.a':{'provides':{'x.api':{}},'requires':{'packages':{'author.app':'*'}}}}
  self.assertEqual(len(dependency_options(self.p,self.diag('provider.missing','requires.interfaces.x.api'),c,{})),1)

if __name__=='__main__':unittest.main()
