"""Contract gates for rebuilding a native engine without touching author packages."""
import copy
import importlib.util
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from check_surface import check
import weave

# unittest discovery puts weave.py first on sys.path; normal CLI imports it
# through the weave namespace instead.
spec = importlib.util.spec_from_file_location("native_surface", Path(__file__).parents[1]/"native_surface.py")
surface = importlib.util.module_from_spec(spec)
frame_spec=importlib.util.spec_from_file_location("weave.frames",Path(__file__).with_name("frames.py"))
frames=importlib.util.module_from_spec(frame_spec)
with patch.dict(sys.modules, {"weave.weave": weave,"weave.frames":frames}):
    frame_spec.loader.exec_module(frames)
    spec.loader.exec_module(surface)
    open_spec=importlib.util.spec_from_file_location("weave.open_frames",Path(__file__).with_name("open_frames.py"))
    opened=importlib.util.module_from_spec(open_spec)
    open_spec.loader.exec_module(opened)
    semantic_spec=importlib.util.spec_from_file_location("weave.semantic_frames",Path(__file__).with_name("semantic_frames.py"))
    semantic=importlib.util.module_from_spec(semantic_spec)
    with patch.dict(sys.modules, {"weave.open_frames":opened}):
        semantic_spec.loader.exec_module(semantic)


class SurfaceTests(unittest.TestCase):
    def test_compatible_additive_replacement(self):
        prior = dict(parameters=["int"], result="void", abi=1, channels=["enter","exit","arg0"])
        fresh = dict(prior, channels=prior["channels"]+["replace"])
        self.assertTrue(surface.compatible_contract(prior, fresh))
        self.assertFalse(surface.compatible_contract(fresh, prior))
        for changed in (dict(abi=2),dict(parameters=["float"]),dict(result="int"),
                        dict(channels=["exit","enter","arg0","replace"]),
                        dict(channels=["enter","exit","replace"]),
                        dict(channels=fresh["channels"]+["replace"])):
            self.assertFalse(surface.compatible_contract(prior, {**fresh,**changed}))

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.game = Path(folder.name)/"game"
        self.game.mkdir()
        self.out = self.game.parent/"isolated"
        self.catalog = self.out/"functions.json"
        game = patch.object(surface,"GAME",self.game)
        game.start()
        self.addCleanup(game.stop)

    def emit(self, code, path="first.cpp", aliases=None, targets=("windows","android"), typed=False):
        (self.game/path).write_text(code,encoding="utf8")
        surface.publish(self.out, {path:targets}, aliases or {}, self.catalog if self.catalog.exists() else None,typed=typed)
        check(self.out,self.game)
        return json.loads(self.catalog.read_bytes())["functions"]

    @staticmethod
    def auto(code, path="first.cpp"):
        return weave.weave(code.encode(),"game/"+path)[1][0]["id"]

    def publish_open(self,code):
        (self.game/"test.cpp").write_text(code,encoding="utf8")
        with patch.dict(sys.modules, {"weave.open_frames":opened,"weave.semantic_frames":semantic}):
            surface.publish(self.out,{"test.cpp":["windows","android"]},{},
                            self.catalog if self.catalog.exists() else None,typed=True,open_abi=True)
        check(self.out,self.game)
        return json.loads(self.catalog.read_bytes())

    def test_repeat_open_generation_preserves_new_record_members(self):
        code="""namespace sample {
        using Choice=std::variant<std::monostate,int,std::string>;
        struct Value { Choice data; bool end; };
        Value get(){return {};}
        std::vector<std::pair<Value,int>> entries(){return {};}
        }"""
        doc=self.publish_open(code)
        self.assertEqual(doc,self.publish_open(code))
        self.assertEqual(doc["openAbi"],2)
        self.assertEqual([f["name"] for f in doc["types"]["sample::Value"]["fields"]],["data","end"])
        self.assertEqual(len(doc["functions"]),2)
        self.assertTrue(all(row["frame"]["replace"] for row in doc["functions"]))

    def test_borrowed_around_accepts_only_exact_observer_history(self):
        code="int& member(int i){static int x;return x;}"
        fresh=self.publish_open(code)
        old=copy.deepcopy(fresh)
        row=old["functions"][0]
        frame=row["frame"]
        self.assertIn(',5,"',(self.out/"native_sites.inc").read_text())
        compat=frame.pop("compatibleFingerprints")
        frame.pop("returnPolicy")
        frame["phases"]=["before","after"]
        frames.identity(row)
        self.assertEqual(compat,[frame["fingerprint"]])
        self.catalog.write_text(json.dumps(old))
        self.assertEqual(self.publish_open(code),fresh)
        self.assertEqual(self.publish_open(code),fresh)
        frame["fingerprint"]="1"*64
        self.catalog.write_text(json.dumps(old))
        with self.assertRaisesRegex(ValueError,"ABI breaks"):
            self.publish_open(code)

    def test_borrow_requires_matching_source_and_no_auto_template(self):
        code="""int& choose(int& x, int y, int& z){return x;}
        int* ptr(int* x){return x;}
        int& member(){static int x;return x;}
        auto& deduced(){static int x;return x;}"""
        rows={r["signature"].split("(")[0]:r for r in self.publish_open(code)["functions"]}
        self.assertEqual(rows["choose"]["frame"]["borrowFrom"],[0,2])
        self.assertEqual(rows["ptr"]["frame"]["borrowFrom"],[0])
        self.assertEqual(rows["member"]["frame"]["phases"],["before","around","after"])
        self.assertEqual(rows["member"]["frame"]["returnPolicy"],"original-only")
        self.assertFalse(rows["member"]["frame"]["replace"])
        self.assertNotIn("frame",rows["deduced"])

    def test_opaque_alias_and_ambiguous_alias_do_not_become_values(self):
        db=opened.Types()
        db.aliases={"a::A":{"int","double"},"b::A":{"int"},"b::R":{"R"}}
        self.assertIsNone(db.resolve("A","a"))
        self.assertIsNone(db.resolve("A","c"))
        self.assertEqual(db.resolve("A","b::inner"),"int")
        self.assertIsNone(db.resolve("R","b"))
        self.assertIsNone(db.resolve("std::vector<bool>","a"))
        self.assertIsNone(db.resolve("std::pair<int,Unknown>","a"))

    def test_body_move_rename_keep_all_channel_ids_and_fingerprints(self):
        old, = self.emit("int f(int a, const X &x){return a;}")
        newer, = self.emit("\n\nint f(int b, const X& y){return b+42;}")
        self.assertEqual(old["sites"],newer["sites"])
        code = "int renamed(int b, const X& y){return b-2;}"
        aliases = {self.auto(code,"new.cpp"):old["id"]}
        moved, = self.emit(code,"new.cpp",aliases)
        self.assertEqual(old["sites"],moved["sites"])
        self.assertNotEqual(old["autoId"],moved["autoId"])
        another, = self.emit(code.replace("b-2","b-3"),"new.cpp")
        self.assertEqual(another["sites"],old["sites"])

    def test_breaks_rejected_even_if_author_tries_to_reuse_id(self):
        old, = self.emit("int f(int a){return a;}")
        prior=(self.out/"game/first.cpp").read_bytes()
        for code in ["int f(float a){return 1;}", "float f(int a){return 2;}",
                     "int f(int){return 1;}", "int f(int& a){return a;}"]:
            with self.assertRaisesRegex(ValueError,"ABI breaks"):
                self.emit(code,aliases={self.auto(code):old["id"]})
            self.assertEqual(prior,(self.out/"game/first.cpp").read_bytes())
            self.assertEqual(old["id"],json.loads((self.out/"breaking.json").read_bytes())[0]["id"])
        with self.assertRaisesRegex(ValueError,"ABI breaks"):
            self.emit("void unrelated(){}")
        with self.assertRaisesRegex(ValueError,"ABI breaks"):
            self.emit("int f(int a){return a;}", targets=("windows",))

    def test_collision_stale_and_tamper(self):
        code="void a(){} void b(){}"
        with self.assertRaisesRegex(ValueError,"Ambiguous native"):
            self.emit(code,aliases={self.auto("void b(){}"):self.auto(code)})
        self.emit(code)
        (self.game/"first.cpp").write_text("void b(){}")
        with self.assertRaisesRegex(ValueError,"Stale native"):
            check(self.out,self.game)
        self.emit(code)
        (self.out/"native_sites.inc").write_text("bad")
        with self.assertRaisesRegex(ValueError,"Stale native"):
            check(self.out,self.game)

    def test_declaration_only_noreturn_and_local_classes(self):
        (self.game/"a.h").write_text("struct X { [[noreturn]] static void fail(); };")
        (self.game/"a.cpp").write_text("void X::fail(){throw 2;} int f(){struct L{int g(){return 4;}};return L{}.g();}")
        surface.publish(self.out,{"a.cpp":["windows"],"a.h":["windows"]},{},None)
        rows=json.loads(self.catalog.read_bytes())["functions"]
        failure, = [r for r in rows if "fail" in r["signature"]]
        self.assertEqual(set(failure["sites"]),{"enter","exit"})
        self.assertTrue(any("::local::" in r["signature"] for r in rows))

    def test_typed_rename_preserves_frame_and_method_contract(self):
        code="struct Box { int x; int get(int delta) const { return x+delta; } };"
        first,=self.emit(code,typed=True)
        self.assertEqual(first["frame"]["owner"],"Box")
        self.assertEqual(len(first["frame"]["fingerprint"]),64)
        newer,=self.emit(code.replace("delta","step"),typed=True)
        self.assertEqual(newer["frame"]["fingerprint"],first["frame"]["fingerprint"])
        self.assertEqual(newer["frame"]["target"],first["frame"]["target"])
        self.assertEqual(newer["sites"],first["sites"])
        # Adding a method or field to a handle-only owner is additive.
        self.emit(code.replace("int x;","int y; int x; void clear(){x=0;}"),typed=True)

    def test_fields_factory_and_type_fail_before_publishing(self):
        self.emit("struct Box { int x; int y; };",typed=True)
        # Field order and file location are not part of the JSON visitor.
        self.emit("struct Box { int y; int x; };",path="moved.h",typed=True)
        snapshots={p:p.read_bytes() for p in (self.catalog,self.out/"game/moved.h",self.out/"native_sites.inc",
                                            self.out/"inputs.json",self.out/"outputs.json")}
        for member,code in [
            ("fields.x","struct Box { int z; int y; };"),
            ("fields.x","struct Box { float x; int y; };"),
            ("fields.x","struct Box { const int x; int y; };"),
            ("factory","class Box { public: int x; int y; };"),
            ("type","struct Other { int x; int y; };")]:
            with self.subTest(member=member,code=code):
                with self.assertRaisesRegex(ValueError,"ABI breaks"):
                    self.emit(code,path="moved.h",typed=True)
                failures=json.loads((self.out/"breaking.json").read_bytes())
                self.assertIn("Box "+member,[r["signature"] for r in failures])
                self.assertTrue(all(p.read_bytes()==value for p,value in snapshots.items()))

    def test_value_shape_and_borrowed_additions(self):
        code=("namespace a { struct Box { int x; }; Box result(){return Box{};} } "
              "namespace b { struct Box { int x; }; int read(Box& box){return box.x;} } "
              "struct Input { int n; }; int run(Input in){return in.n;} "
              "struct Row { int n; }; int count(std::vector<Row>& rows){return int(rows.size());}")
        self.emit(code,typed=True)
        newer=code.replace("namespace b { struct Box {","namespace b { struct Box { int extra;")
        self.emit(newer,typed=True)
        with self.assertRaisesRegex(ValueError,"ABI breaks"):
            self.emit(newer.replace("namespace a { struct Box {","namespace a { struct Box { int added;")
                      .replace("int n;","int n; int added;"),typed=True)
        failures=json.loads((self.out/"breaking.json").read_bytes())
        self.assertEqual({r["signature"] for r in failures},
                         {n+" by-value fields.added" for n in ("a::Box","Input","Row")})

    def test_methods_are_positional_and_const_sensitive(self):
        method=dict(name="f",result="int",parameters=[dict(name="a",type="int"),dict(name="b",type="bool")],const=True)
        previous={"functions":[],"types":{"T":dict(factory=False,fields=[],methods=[method])}}
        for change in ("removed","renamed","return","const","order","arity"):
            with self.subTest(change=change):
                after=copy.deepcopy(previous["types"])
                methods=after["T"]["methods"]
                if change=="removed":methods.clear()
                elif change=="renamed":methods[0]["name"]="other"
                elif change=="return":methods[0]["result"]="bool"
                elif change=="const":methods[0]["const"]=False
                elif change=="order":methods[0]["parameters"].reverse()
                else:methods[0]["parameters"].pop()
                errors=surface.reflection_breaks(previous,after)
                self.assertEqual(errors[0]["signature"],"T methods.f")

    def test_v2_fingerprint_or_frame_loss_rejected_independently_of_v1(self):
        code="int f(int a){return a;}"
        old,=self.emit(code)
        typed,=self.emit(code,typed=True)
        self.assertEqual(typed["sites"],old["sites"])
        with self.assertRaisesRegex(ValueError,"ABI breaks"):
            self.emit(code)
        baseline=json.loads(self.catalog.read_bytes())
        for key,value in (("fingerprint","0"*64),("phases",["after"]),("owner","Other"),("replace",False)):
            with self.subTest(key=key):
                changed=copy.deepcopy(baseline)
                changed["functions"][0]["frame"][key]=value
                external=self.game.parent/"previous.json"
                external.write_text(json.dumps(changed))
                with self.assertRaisesRegex(ValueError,"ABI breaks"):
                    surface.publish(self.out,{"first.cpp":["windows","android"]},{},external,typed=True)
                failure,=json.loads((self.out/"breaking.json").read_bytes())
                self.assertEqual(failure["wasFrame"][key],value)
                self.assertNotEqual(failure["nowFrame"][key],value)
                self.assertEqual(json.loads(self.catalog.read_bytes()),baseline)


if __name__ == "__main__":
    unittest.main()
