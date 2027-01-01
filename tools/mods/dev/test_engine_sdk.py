"""SDK and transaction unit checks. acceptance.py --native is the separate live MCP test."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from engine_sdk import Surface
from iteration import iterate, propose
import project
import protocol


ID = "0123456789abcdef"
OWNER = "game::Unit"


def site(channel):
    return dict(target=f"@engine/native::{ID}.{channel}(i32)->i32",fingerprint="a"*64)


def sample():
    actor = dict(fields=[dict(name="hp",type="int",writable=True),
                         dict(name="name",type="std::string",writable=False)],
                 methods=[dict(name="heal",parameters=[dict(name="n",type="int")],result="bool")])
    params = [dict(name="at",type="std::uint64_t",writable=True),
              dict(name="other",type="game::Unit const&",writable=False)]
    frame = dict(**site("frame"),owner=OWNER,parameters=params,result="int",replace=True)
    fn = dict(id=ID,signature=OWNER+"::Move(std::uint64_t,game::Unit const&)",frame=frame,
              sites={"arg0":site("arg0")},source="game/core/unit.cpp",line=14,
              platforms=["windows","android"])
    return dict(format=2,types={OWNER:actor},functions=[fn])


class SDKTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.path = self.root / "functions.json"
        self.path.write_text(json.dumps(sample()), encoding="utf-8")
        self.sdk = Surface(self.path)

    def test_search_and_metadata(self):
        self.assertEqual(self.sdk.search(query="move unit",channel="frame",platform="windows")["items"][0]["id"],ID)
        self.assertEqual(self.sdk.search(query="heal",kind="type")["items"][0]["id"],OWNER)
        self.assertFalse(self.sdk.search(platform="other")["items"])
        self.assertFalse(self.sdk.search(offset=1)["items"])
        self.assertEqual(self.sdk.inspect(ID)["object"],self.sdk.inspect(OWNER)["object"])
        for bad in (-1,0,101,True):
            with self.assertRaises(ValueError):
                self.sdk.search(limit=bad)
        with self.assertRaises(ValueError):
            self.sdk.hook(ID,handler="x(){}")
        with self.assertRaises(ValueError):
            self.sdk.hook(ID,channel="arg1")

    def test_declarations_and_templates(self):
        text = self.sdk.declarations(ID)["declaration"]
        self.assertIn("Pal4Site_"+ID,text)
        self.assertIn('op: "get"; index: 0}): Int64;',text)
        self.assertIn('op: "set"; index: 0; value: Int64',text)
        self.assertIn('Handle<"game::Unit">',text)
        self.assertIn('op: "create"',text)
        self.assertIn('op: "destroy"; handle: Owned<"game::Unit">',text)
        self.assertIn('method: "heal"; args: [number]}): boolean;',text)
        self.assertIn('readonly "name": string;',text)
        self.assertNotIn('op: "set"; index: 1',text)
        self.assertNotIn('field: "name"; value:',text)
        for phase,op in [("before","get"),("after","result"),("around","next"),("replace","original")]:
            item = self.sdk.hook(ID,phase=phase)
            self.assertIn('frame(token, {"op": "'+op+'"',item["source"])
            self.assertIn("return token;",item["source"])
            self.assertNotIn("import ",item["source"])
            self.assertEqual(item["hook"]["fingerprint"],"a"*64)
        wasm = self.sdk.hook(ID,phase="around",language="wasm")["source"]
        self.assertIn("pal4_frame(token,",wasm)
        self.assertIn("next",wasm)
        self.sdk.rows[ID]["frame"]["phases"]=["after"]
        self.assertEqual(self.sdk.hook(ID)["hook"]["phase"],"after")
        with self.assertRaises(ValueError):
            self.sdk.hook(ID,phase="before")

    def test_open_abi_two_alias_variant_and_borrow(self):
        doc=sample();doc["openAbi"]=2
        doc["aliases"]={"game::ScriptValue":"std::variant<std::monostate, int, std::pair<int, std::string>>"}
        doc["enums"]=["game::Choice"]
        frame=doc["functions"][0]["frame"]
        frame["parameters"]=[{"name":"","type":"int","writable":False},
                             {"name":"choice","type":"Choice","writable":False}]
        frame["result"]="ScriptValue";frame["resolvedResult"]="game::ScriptValue"
        self.path.write_text(json.dumps(doc),encoding="utf-8");sdk=Surface(self.path)
        decl=sdk.declarations(ID)["declaration"]
        self.assertIn('{index: 0; value: null} | {index: 1; value: number} | {index: 2; value: [number, string]}',decl)
        self.assertNotIn('op: "get"; index: 0',decl)
        self.assertIn('op: "get"; index: 1}): number;',decl)
        self.assertNotIn('op: "next"',decl)
        self.assertIn('modNext(token)',sdk.hook(ID,phase="around")["source"])
        frame["result"]="const game::Unit&";frame["borrowFrom"]=[0,1]
        self.path.write_text(json.dumps(doc),encoding="utf-8");sdk=Surface(self.path)
        decl=sdk.declarations(ID)["declaration"]
        self.assertIn('value: {fromArg: 0} | {fromArg: 1}',decl)
        self.assertIn('op: "result"}): {fromArg: number; handle?: number}',decl)

    def test_presence_and_required_original(self):
        frame=self.sdk.rows[ID]["frame"]
        frame.update(result="std::unique_ptr<Widget>",returnPolicy="presence-or-empty",replace=True)
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn('op: "return"; value: false',decl)
        self.assertIn('op: "result"}): boolean;',decl)
        frame.update(result="Widget&",returnPolicy="original-only",borrowFrom=[],replace=False,
                     phases=["before","around","after"])
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertNotIn('op: "return"',decl)
        self.assertIn('op: "original"',decl)
        with self.assertRaises(ValueError):
            self.sdk.hook(ID,phase="replace")

    def test_effect_state_value(self):
        frame=self.sdk.rows[ID]["frame"]
        frame.update(parameters=[],owner="",valueCodec="pal4.effect-render-state/1",result="EffectRenderState")
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn('type EffectFactor = 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9;',decl)
        self.assertIn('type EffectStateValue = {source: EffectFactor; destination: EffectFactor;',decl)
        self.assertIn('depthWrite: boolean; cull: 1 | 2 | 3; particle: "none"',decl)
        for op in ("result","original"):
            self.assertIn('op: "'+op+'"}): EffectStateValue;',decl)
        self.assertIn('op: "return"; value: EffectStateValue',decl)
        for op in ("get","set","self"):
            self.assertNotIn('op: "'+op+'"',decl)
        self.assertEqual(self.sdk.audit(ID)["valueCodec"],"pal4.effect-render-state/1")
        for language in ("ts","wasm"):
            source=self.sdk.hook(ID,phase="after",language=language)["source"]
            self.assertIn("source/destination 0..9",source)
            self.assertIn("result",source)
            self.assertNotIn('"get"',self.sdk.hook(ID,phase="before",language=language)["source"])

    def test_focus_action_closed_domain(self):
        frame=self.sdk.rows[ID]["frame"]
        frame.update(parameters=[],owner="",valueCodec="pal4.focus-action/1",result="CombatViewAction")
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn('type FocusActionValue = {kind: ""; stage: ""; target: 0}',decl)
        self.assertIn('kind: "stunt"; stage: "perform" | "return"; target: number',decl)
        self.assertIn('kind: "defend" | "flee"; stage: "perform"; target: 0',decl)
        for op in ("result","original"):
            self.assertIn('op: "'+op+'"}): FocusActionValue;',decl)
        self.assertIn('op: "return"; value: FocusActionValue',decl)
        for op in ("get","set","self"):
            self.assertNotIn('op: "'+op+'"',decl)
        self.assertEqual(self.sdk.audit(ID)["valueCodec"],"pal4.focus-action/1")
        for language in ("ts","wasm"):
            source=self.sdk.hook(ID,phase="after",language=language)["source"]
            self.assertIn("{kind,stage,target}",source)
            self.assertIn("result",source)
            before=self.sdk.hook(ID,phase="before",language=language)["source"]
            self.assertNotIn('"get"',before)
            self.assertNotIn("pal4_frame(",before)

    def test_rgba8_result_only(self):
        frame=self.sdk.rows[ID]["frame"]
        frame.update(parameters=[dict(name="c",type="const float*",writable=False)],
                     owner="",valueCodec="pal4.rgba8/1",result="rw::RGBA")
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn("type Rgba8Value = [number, number, number, number];",decl)
        for op in ("result","original"):
            self.assertIn('op: "'+op+'"}): Rgba8Value;',decl)
        self.assertIn('op: "return"; value: Rgba8Value',decl)
        for op in ("get","set","self"):
            self.assertNotIn('op: "'+op+'"',decl)
        self.assertEqual(self.sdk.audit(ID)["valueCodec"],"pal4.rgba8/1")
        for language in ("ts","wasm"):
            source=self.sdk.hook(ID,phase="after",language=language)["source"]
            self.assertIn("[red,green,blue,alpha]",source)
            self.assertIn("result",source)
            before=self.sdk.hook(ID,phase="before",language=language)["source"]
            self.assertNotIn('"get"',before)
            self.assertNotIn("pal4_frame(",before)

    def test_math_result_tuples(self):
        frame=self.sdk.rows[ID]["frame"]
        for codec,result,declared in [("pal4.vector3/1","rw::V3d","Vector3Value"),
                                      ("pal4.affine3/1","rw::Matrix","Affine3Value")]:
            frame.update(parameters=[],owner="",valueCodec=codec,result=result)
            decl=self.sdk.declarations(ID)["declaration"]
            self.assertIn('type Vector3Value = [number, number, number];',decl)
            if declared=="Affine3Value":
                self.assertIn('type Affine3Value = [Vector3Value, Vector3Value, Vector3Value, Vector3Value];',decl)
            for op in ["original","result"]:
                self.assertIn('op: "'+op+'"}): '+declared+';',decl)
            self.assertIn('op: "return"; value: '+declared,decl)
            self.assertNotIn("flags:",decl)
            self.assertEqual(self.sdk.audit(ID)["valueCodec"],codec)

    def test_stable_optional_text(self):
        frame=self.sdk.rows[ID]["frame"]
        frame.update(valueCodec="pal4.optional-text/1",result="std::optional<std::string_view>")
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn('op: "return"; value: string | {hex: string} | null',decl)
        self.assertIn('op: "result"}): string | {hex: string} | null',decl)
        self.assertIn('op: "original"}): string | {hex: string} | null',decl)
        self.assertEqual(self.sdk.audit(ID)["valueCodec"],"pal4.optional-text/1")

    def test_projection_codecs_and_address_loan(self):
        frame=self.sdk.rows[ID]["frame"]
        frame.update(valueCodec="pal4.draw-appearance/1",result="std::vector<DrawAppearance>")
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn("uv: [DrawUv, DrawUv]",decl)
        self.assertIn("modulate_material: boolean | null",decl)
        self.assertIn('op: "return"; value: Array<DrawAppearanceValue>',decl)
        self.assertEqual(self.sdk.audit(ID)["valueCodec"],"pal4.draw-appearance/1")
        params=frame["parameters"]
        frame.update(owner="opaque::Effect",parameters=[])
        self.assertNotIn('op: "self"',self.sdk.declarations(ID)["declaration"])
        self.assertNotIn('"op": "self"',self.sdk.hook(ID,phase="before")["source"])
        frame.update(owner=OWNER,parameters=params)
        frame.update(valueCodec="pal4.floor-hit/1",result="std::optional<FloorHit>")
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn("position: [number, number, number]; triangle: number",decl)
        self.assertIn('op: "result"}): FloorHitValue | null',decl)
        self.assertNotIn('op: "get"; index: 0',decl)
        self.assertIn('op: "get"; index: 1}): [number, number, number]',decl)
        self.assertIn('"index": 1',self.sdk.hook(ID,phase="before")["source"])
        frame.update(valueCodec="unsupported")
        with self.assertRaises(ValueError):self.sdk.declarations(ID)
        del frame["valueCodec"]
        frame.update(result="std::array<float,3>*",borrowFrom=[1])
        frame["parameters"][1].update(type="std::array<float,3>&",writable=True)
        decl=self.sdk.declarations(ID)["declaration"]
        self.assertIn('op: "get"; index: 1}): Array<number>',decl)
        self.assertIn('op: "return"; value: {fromArg: 1}',decl)
        self.assertNotIn("{fromArg: 0}",decl)

    def test_observer_and_retired_never_offer_replacement(self):
        doc=sample();doc["openAbi"]=2;frame=doc["functions"][0]["frame"]
        frame["replace"]=False;frame["phases"]=["before","after"];frame["borrowFrom"]=[]
        self.path.write_text(json.dumps(doc),encoding="utf-8");sdk=Surface(self.path)
        decl=sdk.declarations(ID)["declaration"]
        for op in ('op: "return"','op: "next"','op: "original"'):self.assertNotIn(op,decl)
        sdk.rows[ID]["retired"]="removed"
        with self.assertRaises(ValueError):sdk.hook(ID)

    def test_semantic_audit_matches_catalog_and_keeps_compile_evidence_separate(self):
        import hashlib
        digest=hashlib.sha256(self.path.read_bytes()).hexdigest()
        semantic={"format":1,"catalogHash":digest,"complete":True,"sites":{
            ID:{"status":"matched","restriction":"conditional-body","reason":"conditional", "observed":["windows"]}}}
        (self.root/"semantic.json").write_text(json.dumps(semantic),encoding="utf-8")
        sdk=Surface(self.path);audit=sdk.audit(ID)
        self.assertEqual(audit["restriction"],"conditional-body")
        self.assertEqual(audit["observedPlatforms"],["windows"])
        self.assertIn("not runtime",audit["platformEvidence"])
        semantic["catalogHash"]="0"*64
        (self.root/"semantic.json").write_text(json.dumps(semantic),encoding="utf-8")
        with self.assertRaises(ValueError):Surface(self.path)

    def test_late_candidate_apply_is_rolled_back(self):
        p=project.Project(self.root/"late-session",self.root/"late-workspace",self.root/"host",self.root/"cc",self.root/"key")
        path="demo.power/src/power.ts";revision=p.revision();original=p.read(path,raw=True);edit=original+"\n// changed\n"
        old={"digest":"old", "plan":{"lock":{"id":"old"}}}
        class Player:
            alive=True
            def __init__(self):self.lock=old["plan"]["lock"];self.digest="old"
            def send(self,op):return {"lockSha256":self.digest,"lock":self.lock}
        class Session:
            headless=True;active=old;candidate=None;generation=0
            def __init__(self):self.project=p;self.player=Player()
            def status(self):return {"pinned":False,"lockSha256":self.player.digest,"lock":self.player.lock}
            def build(self,rev,edits,save):
                p._path(path).write_text(edits[path],encoding="utf-8",newline="")
                return {"digest":"new","plan":{"lock":{"id":"new"}},"revision":p.revision(),"requiresRestart":[]}
            def apply(self,candidate):
                self.player.digest=candidate["digest"];self.player.lock=candidate["plan"]["lock"]
                if candidate["digest"]=="new":raise project.ProjectError("runtime.timeout","lost receipt")
                self.active=candidate;return {}
        session=Session()
        with patch.object(p,"verify"), self.assertRaises(project.ProjectError) as result:
            iterate(session,revision,{path:edit},False)
        self.assertEqual(result.exception.diagnostic["rollback"]["runtime"],"restored")
        self.assertEqual(session.player.digest,"old")
        self.assertEqual(p.read(path,raw=True),original)

    def test_legacy_and_fingerprint(self):
        del self.sdk.rows[ID]["frame"]
        item = self.sdk.hook(ID,channel="arg0")
        self.assertEqual(item["hook"]["phase"],"before")
        self.assertIn("SlotHandler",self.sdk.declarations(ID)["declaration"])
        with self.assertRaises(ValueError):
            self.sdk.hook(ID,channel="frame")
        self.sdk.rows[ID]["sites"]["arg0"]["target"] = "another"
        with self.assertRaises(ValueError):
            self.sdk.hook(ID,channel="arg0")

    def test_mcp_schema(self):
        for key in ("sdk.search","sdk.inspect","sdk.audit","sdk.hook","sdk.types"):
            self.assertNotIn("expectedGeneration",protocol.schema(key)["inputSchema"]["required"])
        self.assertEqual(set(protocol.schema("runtime.iterate")["inputSchema"]["required"]),
                         {"expectedRevision","expectedGeneration"})

    def test_export_signed_plan_requires_matching_fingerprint(self):
        target = site("frame")["target"]
        plan = {"lock":{"hooks":{target:{}}},"engineFunctions":{target:site("frame")}}
        self.assertEqual(self.sdk.export_plan(plan,self.root/"engine"),[ID])
        self.assertIn("Pal4Site_"+ID,(self.root/"engine"/(ID+".d.ts")).read_text("utf-8"))
        plan["engineFunctions"][target]["fingerprint"] = "0"*64
        with self.assertRaises(ValueError):
            self.sdk.export_plan(plan,self.root/"bad")
        self.assertFalse((self.root/"bad").exists())

    def test_native_edit_has_no_restart_and_no_implicit_write(self):
        p = project.Project(self.root/"session",self.root/"workspace",self.root/"host",self.root/"cc",self.root/"key")
        before = p.revision()
        original = project.structure(p.workspace)
        options = dict(id=ID,package="demo.power")
        with patch("iteration.run",return_value={"key":"bad"}):
            with self.assertRaises(project.ProjectError):
                propose(p,self.sdk,options)
        with patch("iteration.run",return_value=dict(key=site("frame")["target"],fingerprint="a"*64)):
            candidate = propose(p,self.sdk,options)
        self.assertEqual(p.revision(),before)
        for name,text in candidate["edits"].items():
            p._path(name).write_text(text,encoding="utf-8",newline="")
        self.assertEqual(project.structure(p.workspace),original)
        path = p._path("demo.power/src/power.ts")
        with path.open("a", encoding="utf-8") as f:
            f.write("\nlet persistentValue = 5;\n")
        self.assertNotEqual(project.structure(p.workspace),original)

    def test_failed_preflight_restores_only_owned_edits(self):
        p = project.Project(self.root/"s",self.root/"w",self.root/"host",self.root/"cc",self.root/"key")
        name = "demo.power/src/power.ts"
        before = p.revision()
        p.draft(name,"bad proposal")
        # No player process is created. This unit exercises only the failure
        # boundary before any runtime command; see acceptance.py for live apply.
        class Failed:
            headless = False
            project = p
            active = object()
            def status(self):
                return {"paused":True,"pinned":False}
            def build(self, revision, edits, save):
                p._path(name).write_bytes(edits[name].encode("utf-8"))
                p.discard(name)
                raise project.ProjectError("build.failed","deliberate compile diagnostic")
        with patch.object(p,"verify"), self.assertRaises(project.ProjectError) as failure:
            iterate(Failed(),before,{name:"bad proposal"},True)
        self.assertEqual(p.revision(),before)
        self.assertEqual(p.drafts[name],"bad proposal")
        self.assertEqual(failure.exception.diagnostic["rollback"],dict(runtime="unchanged",sources="restored"))

    @unittest.skipUnless(os.getenv("PAL4_SDK_SURFACE"),"set PAL4_SDK_SURFACE to inspect a real functions.json")
    def test_real_surface(self):
        sdk = Surface(os.environ["PAL4_SDK_SURFACE"])
        rows = sdk.search("PackageMemberStream::Seek",channel="arg0",platform="windows")["items"]
        self.assertTrue(rows)
        self.assertIn("android",rows[0]["platforms"])
        self.assertEqual(sdk.hook(rows[0]["id"],channel="arg0")["hook"]["phase"],"before")
        if sdk.summary()["frames"]:
            for name,phase,op in (("Seek","before","get"),("Position","after","result")):
                row = sdk.search("PackageMemberStream::"+name+"(",channel="frame",platform="windows")["items"][0]
                self.assertIn("android",row["platforms"])
                data = sdk.inspect(row["id"])
                self.assertEqual(data["function"]["frame"]["owner"],"pal4::portable::PackageMemberStream")
                self.assertIn("position_",[x["name"] for x in data["object"]["fields"]])
                decl = sdk.declarations(row["id"])["declaration"]
                self.assertIn('method: "Position"; args: []}): Int64;',decl)
                if not data["object"]["factory"]:
                    self.assertNotIn('op: "create"',decl)
                self.assertIn('"op": "'+op+'"',sdk.hook(row["id"],phase=phase)["source"])
            for row in sdk.search(channel="frame",limit=25)["items"]:
                self.assertIn("modFrame",sdk.hook(row["id"])["source"])
                self.assertIn("type Call",sdk.declarations(row["id"])["declaration"])


if __name__=="__main__":
    unittest.main()
