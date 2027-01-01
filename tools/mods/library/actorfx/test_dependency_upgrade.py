import json,tempfile,unittest,sys
from pathlib import Path
from unittest.mock import patch
from editions import IDS,CLOTH_DEP,UPGRADE,published_edition
import upgrade_dependencies as u

class UpgradeTest(unittest.TestCase):
 def test_edition_versions_and_pins(self):
  cloth=published_edition(IDS[4],{'version':'0.3.0'},UPGRADE,True)
  self.assertEqual(cloth['portEdition'],{'version':'0.3.1','pins':{}})
  pear=published_edition(IDS[1],{'version':'0.2.3'},UPGRADE,True)
  self.assertEqual(pear['portEdition'],{'version':'0.2.5','pins':{IDS[0]:'0.2.4',IDS[4]:'0.3.1'}})
  self.assertEqual(published_edition(IDS[1],{'version':'0.2.3'},None,True)['portEdition']['version'],'0.2.4')
  with self.assertRaises(ValueError):published_edition(IDS[4],{'version':'0.4.0'},UPGRADE,True)
  with self.assertRaises(ValueError):published_edition(IDS[4],{'version':'0.3.0'},{'schema':2},True)
 def test_derivative_does_not_rewrite_input(self):
  with tempfile.TemporaryDirectory() as t:
   root=Path(t);source=root/'source';out=root/'out';store=source/'store';store.mkdir(parents=True)
   (store/'abc').write_bytes(b'unchanged')
   project=source/'projects'/IDS[4];project.mkdir(parents=True)
   original={'id':IDS[4],'version':'0.3.0','requires':{'capabilities':['vk.actorfx.cloth@1']}}
   (project/'mod.json').write_text(json.dumps(original),encoding='utf8')
   receipt={'schema':1,'projects':{IDS[4]:'old'}};(source/'receipt.json').write_text(json.dumps(receipt))
   registry=root/'registry.json';registry.write_text('{"entries":{}}')
   with patch.object(u,'editions',return_value=iter(())):
    u.upgrade(source,registry,out)
   self.assertEqual(json.loads((project/'mod.json').read_text(encoding='utf8')),original)
   self.assertEqual(json.loads((out/'projects'/IDS[4]/'mod.json').read_text(encoding='utf8'))['requires']['packages'],CLOTH_DEP)
   self.assertEqual(json.loads((out/'receipt.json').read_text(encoding='utf8'))['dependencyUpgrade'],UPGRADE)
   self.assertEqual((store/'abc').read_bytes(),(out/'store/abc').read_bytes())
 def test_real_assembler_keeps_origin_and_updates_pins(self):
  library=Path('I:/PAL4/worktrees/vk-mod-s2/tools/mods/library');sys.path.insert(0,str(library))
  from assemble import port_manifest
  entries=json.loads((library/'sources.json').read_text(encoding='utf8'))['entries']
  for name in (IDS[4],IDS[1]):
   original=entries[name];row=published_edition(name,original,UPGRADE,True)
   origin={'id':name,**{k:original[k] for k in ('version','sha256','sourceKey','author')}}
   requires={'capabilities':[],'packages':dict(CLOTH_DEP) if name==IDS[4] else {IDS[0]:'0.2.3',IDS[3]:'0.6.4',IDS[4]:'0.3.0'}}
   manifest={'id':name,'version':original['version'],'author':original['author'],'origin':origin,'requires':requires}
   result=port_manifest(name,manifest,row)
   self.assertEqual(result['origin'],origin)
   self.assertEqual(result['version'],'0.3.1' if name==IDS[4] else '0.2.5')
   self.assertEqual(result['requires']['packages'][IDS[3]],'>=0.6.4' if name==IDS[4] else '0.6.4')
   if name==IDS[1]:self.assertEqual(result['requires']['packages'][IDS[4]],'0.3.1')
 def test_reject_existing_output(self):
  with tempfile.TemporaryDirectory() as t:
   root=Path(t);source=root/'s';source.mkdir();out=root/'existing';out.mkdir()
   with self.assertRaises(ValueError):u.upgrade(source,root/'unused',out)
if __name__=='__main__':unittest.main()
