"""Offline invariants for Aither portable control declarations."""
import json,unittest,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def read(name,rel):return json.loads((ROOT/('aither.'+name)/rel).read_text(encoding='utf-8-sig'))
class Controls(unittest.TestCase):
 def test_drag_restores_signed_author_conflict_without_changing_source(self):
  m=read('camera_drag','mod.json');self.assertEqual(m['version'],'0.6.1');self.assertEqual(m['legacyPortVersion'],'0.6.0')
  self.assertEqual(m['origin']['version'],'0.5.18');self.assertEqual(m['origin']['sha256'],'14b6074abbe31c4b13973a688fec94103919b99095c758475142b993c78122ac')
  self.assertEqual(m['conflicts'],['aither.camera_zoom'])
  x=read('camera_drag','content/input.json');self.assertEqual((x['drag'],x['reset'],x['zoomMin'],x['zoomMax']),('right','middle',.1,2.5))
  self.assertFalse(m['settings'][x['unlimitedSetting']]['default'])
 def test_existing_assembler_accepts_new_version_and_original_signature(self):
  sys.path.insert(0,str(ROOT))
  from assemble import port_manifest
  entry=json.loads((ROOT/'sources.json').read_text(encoding='utf8'))['entries']['aither.camera_drag']
  manifest=read('camera_drag','mod.json');resolved=port_manifest('aither.camera_drag',manifest,entry)
  self.assertEqual(resolved['version'],'0.6.1');self.assertEqual(resolved['legacyPortVersion'],'0.6.0')
  self.assertEqual(resolved['origin']['sha256'],entry['sha256']);self.assertEqual(resolved['conflicts'],['aither.camera_zoom'])
 def test_hide_and_battle_remain_explicitly_mutually_exclusive(self):
  hide=read('hide_ui','mod.json');battle=read('battle_menu_beta','mod.json')
  self.assertIn('aither.battle_menu_beta',hide['conflicts']);self.assertIn('aither.hide_ui',battle['conflicts'])
  control=read('battle_menu_beta','content/controls.json')['actions'][0]
  self.assertEqual(control['key'],'F10');self.assertEqual(set(control['keep']),{'commands','selection','menuPointer'})
 def test_pause_and_capture_defaults(self):
  actions=read('frame_pause','content/controls.json')['actions']
  self.assertEqual([(a['effect'],a['key'],a.get('flipShift',False)) for a in actions],[('clock','F11',False),('step','F11',True)])
  action=read('screenshot','content/policy.json')['actions'][0]
  self.assertEqual((action['effect'],action['key'],action['codecSetting']),('capture','F8','format'))
  self.assertEqual(read('screenshot','mod.json')['settings']['format']['default'],'png')
if __name__=='__main__':unittest.main()
