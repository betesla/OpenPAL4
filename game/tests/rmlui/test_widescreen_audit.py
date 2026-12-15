"""Historical rules move local coordinates, including ruled parents."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'tools/ui/rmlui'))
from audit_widescreen_coverage import audit


class WidescreenAuditTests(unittest.TestCase):
    def test_zero_rule_profiles_still_resolve_source_trigger(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            (root/'source-map.json').write_text(json.dumps([
                {'id':'frame','parent_id':'','layout':'gameInfo.xml','name':'Frame','absolute_box':[0,0,800,600]}]))
            profiles=[{'id':name,'trigger_window_name':'gameInfo/'+name,
                       'pillarbox_policy':'unchanged','rules':[]} for name in ('Root','Frame')]
            (root/'rules.json').write_text(json.dumps({'profiles':profiles}))
            geometry=root/'geometry.tsv'
            geometry.write_text('layout\tcontrol\tx\ty\twidth\theight\tvisible\n')
            result=audit(root,geometry,root/'rules.json',2560,1080)
            self.assertEqual(result['rule_counts'],{})
            self.assertEqual(result['trigger_source_counts'],{'source-missing-or-ambiguous':1,'resolved':1})
            missing,resolved=result['profiles']
            self.assertEqual(missing['trigger_source']['candidate_count'],0)
            self.assertEqual(resolved['trigger_source']['control'],'Frame')
            self.assertEqual(resolved['status'],'preservation-policy-needs-visual-review')

    def test_nested_avatar_and_export_file_casing(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            source=[{'id':'panel','parent_id':'','layout':'Battle.xml','name':'Panel','absolute_box':[0,455,800,145]},
                    {'id':'avatar','parent_id':'panel','layout':'Battle.xml','name':'Avatar','absolute_box':[71,455,207,142]}]
            (root/'source-map.json').write_text(json.dumps(source))
            rules={'profiles':[{'id':'battle','trigger_window_name':'battle/Panel','pillarbox_policy':'unchanged','rules':[
                {'id':'panel','window_name':'battle/Panel','horizontal_mode':'stretch_between_edges','horizontal_padding_factor':0,'widescreen_y_offset':0},
                {'id':'avatar','window_name':'battle/Avatar','horizontal_mode':'offset_by_padding_factor','horizontal_padding_factor':.75,'widescreen_y_offset':0}]}]}
            (root/'rules.json').write_text(json.dumps(rules))
            # 1600x600: pad=400. Panel moves -400; avatar moves +300 in
            # that panel, so its screen x is 400-400+71+300=371.
            geometry=root/'geometry.tsv'
            geometry.write_text('layout\tcontrol\tx\ty\twidth\theight\tvisible\nBattle.xml\tPanel\t0\t455\t1600\t145\t1\nBattle.xml\tAvatar\t371\t455\t207\t142\t1\n')
            result=audit(root,geometry,root/'rules.json',1600,600)
            self.assertEqual(result['rule_counts'],{'aligned-geometry':2})
            avatar=result['profiles'][0]['rules'][1]
            self.assertEqual(avatar['historical_expected'],[371,455,207,142])
            self.assertEqual(avatar['ruled_ancestors'],['battle/Panel'])
            rules['profiles'][0]['rules'][1]['widescreen_y_offset']=-70
            (root/'rules.json').write_text(json.dumps(rules))
            geometry.write_text('layout\tcontrol\tx\ty\twidth\theight\tvisible\nBattle.xml\tPanel\t0\t455\t800\t145\t1\nBattle.xml\tAvatar\t71\t455\t207\t142\t1\n')
            self.assertEqual(audit(root,geometry,root/'rules.json',800,600)['rule_counts'],{'aligned-geometry':2})
            source[1]['name']='AVATAR'
            (root/'source-map.json').write_text(json.dumps(source))
            result=audit(root,geometry,root/'rules.json',800,600)
            self.assertEqual(result['rule_counts']['source-missing-or-ambiguous'],1)


if __name__=='__main__':unittest.main()
