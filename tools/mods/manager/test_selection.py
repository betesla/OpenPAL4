"""Headless contract for the desktop enable/disable and resolver-choice UI."""
import unittest

from selection import resolve_choice, toggle, choose_world, family_conflict_options, apply_family_choice
from selection import conflict_choices, saved_choices, reopen_choice


class SelectionTests(unittest.TestCase):
    def test_disable_does_not_erase_unrelated_choices_or_settings(self):
        target = "@service/game.api::compute(i32)->i32"
        profile = {"base": "pal4.base", "enabled": ["demo.one", "demo.two"],
                   "resources": {"slot": "demo.one", "kept": "demo.two"},
                   "providers": {"game.api": "demo.one"},
                   "resourceFamilies": {"actors/1/":"demo.one", "actors/2/":"demo.two"},
                   "replacements": {target: "demo.one/run"},
                   "hookOrder": {target: {"after": ["demo.one/run", "demo.two/op"]}},
                   "settings": {"demo.one": {"amount": 12},"demo.two":{"keep":True}}}
        result = toggle(profile, "demo.one")
        self.assertEqual(result["enabled"], ["demo.two"])
        self.assertEqual(result["resources"], {"kept": "demo.two"})
        self.assertEqual(result["providers"], {})
        self.assertEqual(result["resourceFamilies"], {"actors/2/":"demo.two"})
        self.assertEqual(result["replacements"], {})
        self.assertEqual(result["hookOrder"][target]["after"], ["demo.two/op"])
        self.assertEqual(result["settings"], {"demo.two":{"keep":True}})
        self.assertEqual(profile["settings"]["demo.one"], {"amount":12})
        self.assertEqual(profile["enabled"], ["demo.one", "demo.two"])
        self.assertIn("demo.one", toggle(result, "demo.one")["enabled"])
        with self.assertRaises(ValueError):
            toggle(profile, "pal4.base")

    def test_choose_world_requires_signed_role_and_clears_chapter_choices(self):
        installed = {"alternate": {"role":"base"}, "add": {"role":"extension"}}
        profile = {"base":"chapter", "enabled":["add"], "providers":{"combat":"add"}}
        self.assertEqual(choose_world(profile, "alternate", installed), {"base":"alternate","enabled":[]})
        for invalid in ("unknown", "add"):
            with self.assertRaises(ValueError):
                choose_world(profile, invalid, installed)
        self.assertEqual(profile["enabled"], ["add"])

    def test_atomic_complete_family_options_and_incomplete_fallback(self):
        ids=['author.106','author.107','author.scene1','author.scene2']
        prefixes=['actors/106/','actors/107/','actors/scene1/','actors/scene2/']
        counts=[51,49,11,11]
        work={'id':'author.work','name':'完整作品','members':ids,'families':prefixes}
        catalog={}; all_resources={}
        for package,prefix,count in zip(ids,prefixes,counts):
            resources={prefix+str(i):'content/x' for i in range(count)};all_resources.update(resources)
            catalog[package]={'id':package,'version':'1.0.0','workSigner':'verified-key','work':work,'resources':resources}
        catalog['other.single']={'resources':dict(all_resources),'version':'1.0.0'}
        profile={'base':'world','enabled':ids+['other.single'],'resources':{prefixes[0]+'1':'other.single','ui/title':'x'}}
        diagnostic={'cause':{'field':'resources.'+prefixes[0]+'0','details':{'candidates':[ids[0],'other.single']}}}
        options=family_conflict_options(profile,diagnostic,catalog)
        self.assertEqual(len(options),2)
        self.assertEqual(options[0]['families'],dict(zip(prefixes,ids)))
        self.assertEqual(set(options[1]['families'].values()),{'other.single'})
        changed=apply_family_choice(profile,options[1]['families'])
        self.assertEqual(changed['resources'],{'ui/title':'x'})
        self.assertEqual(sum(counts),122)
        del catalog['other.single']['resources'][prefixes[2]+'0']
        self.assertEqual(family_conflict_options(profile,diagnostic,catalog),[])
        catalog['other.single']['resources'][prefixes[2]+'0']='content/x'
        catalog[ids[1]]['workSigner']='other-signer'
        self.assertEqual(family_conflict_options(profile,diagnostic,catalog),[])
        self.assertIn(prefixes[0]+'1',profile['resources'])

    def test_only_explicit_choices_from_resolver(self):
        for group, name in [("resources", "combat/formation"), ("providers", "game.api"),
                            ("replacements", "@service/game.api::compute(i32)->i32")]:
            diagnostic = {"cause": {"field": group + "." + name, "details": {"candidates": ["a", "b"]}}}
            self.assertIsNone(resolve_choice({}, diagnostic, lambda name, ids: None))
            self.assertIsNone(resolve_choice({}, diagnostic, lambda name, ids: "unknown"))
            self.assertEqual(resolve_choice({}, diagnostic, lambda name, ids: ids[1]), {group: {name: "b"}})
        self.assertIsNone(resolve_choice({}, {"message": "failure"}, lambda name, ids: self.fail()))


class PlayerConflicts(unittest.TestCase):
    def setUp(self):
        self.active=dict(base="base",enabled=["one","two","extra"])
        self.mods={"base":{}, "one":dict(name="同步",version="1.0"), "two":dict(name="同步",version="1.1"),"extra":{}}
    def test_mutual_exclusion_single_base_and_group(self):
        work={"id":"set","name":"套装","members":["one","extra"]}
        for package in work["members"]:self.mods[package]["work"]=work
        self.active.update(settings={"extra":{"n":5},"two":{"n":6}},
                           hookOrder={"one/target":{"after":["two/h"]}},replacements={"x":"extra/f","one/target":"two/g"})
        diag={"cause":{"code":"package.conflict","package":"two","field":"conflicts","details":{"other":"one"}}}
        _,hint,options=conflict_choices(self.active,diag,self.mods)
        self.assertIn("套装",hint); self.assertIn("同步",hint)
        self.assertEqual([x["enabled"] for _,x in options],[["two"],["one","extra"]])
        keep=options[0][1]
        self.assertEqual(keep["settings"],{"two":{"n":6}})
        self.assertFalse(keep["hookOrder"] or keep["replacements"])
        self.assertEqual(len(self.active["enabled"]),3)
        diag["cause"]["package"]="base"
        self.assertEqual(len(conflict_choices(self.active,diag,self.mods)[2]),1)
        diag["cause"]["package"]="absent"
        self.assertIsNone(conflict_choices(self.active,diag,self.mods))
    def test_directory_ignores_other_owners_and_pins(self):
        keys=["rig/"+k for k in ("a","b","pinned","third","next/e","a.ext")]
        keys+=["rig2/a","rig2/b"]
        self.mods["one"]["resources"]=dict.fromkeys(keys+["rig/unique"])
        self.mods["two"]["resources"]=dict.fromkeys(keys)
        self.mods["extra"]["resources"]={"rig/third":"x"}
        self.active["resources"]={"rig/pinned":"one"}
        diag={"cause":{"code":"resource.choice","field":"resources.rig/a","details":{"candidates":["one","two"]}}}
        _,hint,options=conflict_choices(self.active,diag,self.mods)
        self.assertIn("rig/a",hint); self.assertEqual(len(options),4)
        self.assertEqual(options[1][1]["resources"],{"rig/pinned":"one","rig/a":"two"})
        self.assertEqual(options[-1][1]["resources"],{"rig/pinned":"one","rig/a":"two","rig/b":"two","rig/a.ext":"two"})
        self.assertEqual(self.active["resources"],{"rig/pinned":"one"})
        self.active["resourceFamilies"]={"rig/":"one"}
        self.assertEqual(len(conflict_choices(self.active,diag,self.mods)[2]),2)
    def test_non_resource_reopen_preserves_unrelated_choices(self):
        for field,code,candidates in (("providers","provider.choice",["one","two"]),
                                     ("replacements","replacement.choice",["one/f","two/g"])):
            diag={"cause":{"code":code,"field":field+".api.a/b","details":{"candidates":candidates}}}
            _,message,options=conflict_choices(self.active,diag,self.mods)
            self.assertIn("api.a/b",message);self.assertEqual(len(options),2)
            chosen=options[-1][1]
            self.assertEqual(chosen[field]["api.a/b"],candidates[1])
            self.assertEqual(reopen_choice(chosen,*saved_choices(chosen)[0][1:]),self.active)
            self.assertIn("api.a/b",chosen[field])
            diag["cause"]["code"]="trust.missing"
            self.assertIsNone(conflict_choices(self.active,diag,self.mods))
    def test_two_complete_signed_works(self):
        for owner in ("one","two"):
            self.mods[owner].update(resources={"rig/a":"a","rig/b":"b"},workSigner="key-"+owner,
                                     work=dict(id=owner,name=owner,members=[owner],families=["rig/"]))
        diag={"cause":{"code":"resource.choice","field":"resources.rig/a","details":{"candidates":["one","two"]}}}
        _,_,opts=conflict_choices(self.active,diag,self.mods)
        self.assertEqual([o["resourceFamilies"] for label,o in opts],[{"rig/":"one"},{"rig/":"two"}])
        self.assertNotIn("resourceFamilies",self.active)

if __name__ == "__main__":
    unittest.main()
