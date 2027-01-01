"""Run from tools/mods with tree-sitter and tree-sitter-cpp available."""
import hashlib
import sys
import unittest
from pathlib import Path
sys.path[0] = str(Path(__file__).resolve().parents[1])
from weave.semantic_frames import SemanticFrames, Witnesses, codec, loan_upgrade, permitted_address
from weave.open_frames import Types
from weave.weave import weave


def definition():
    return dict(kind="CXX_METHOD", literal=True, functionTry=False, local=False,
                body=22, close=56, platforms=["windows", "android"],
                result=dict(kind="POINTER", pointee="std::array<float, 3>", pointeeConst=False, volatile=False),
                parameters=[dict(kind="LVALUEREFERENCE", name=n, pointee="std::array<float, 3>", pointeeConst=False)
                            for n in ("destination", "operand")])


class SemanticFrameTests(unittest.TestCase):
    def test_emitted_loan_requires_observed_direct_return(self):
        path="game/probe.cpp"
        for body,allowed in ((b"return &operand;",True),
                             (b"if (true) return &operand; return &destination;",False)):
            src=b"std::array<float,3>* Select(std::array<float,3>& destination, std::array<float,3>& operand){"+body+b"}"
            _,rows,_=weave(src,path)
            item=rows[0]
            w=Witnesses.__new__(Witnesses)
            d=definition()
            d.update(body=src.index(b"{"),close=src.index(b"}"))
            w.sites={item["id"]:dict(source=path,signature=item["signature"],status="matched",definitionIndices=[0])}
            w.files={path:dict(sourceHash=hashlib.sha256(src).hexdigest(),definitions=[d])}
            frames=SemanticFrames(src,path,{},{},set(),db=Types(),witnesses=w,platforms=["windows","android"])
            cpp,fns,_=weave(src,path,frames=frames)
            self.assertEqual(fns[0]["frame"]["borrowFrom"],[1] if allowed else [])
            self.assertEqual(b"std::addressof(operand)" in cpp,allowed)
            self.assertNotIn(b"std::addressof(destination)",cpp)

    def test_effect_state_requires_proven_empty_const_receiver(self):
        from weave.frames import identity
        from native_surface import contract
        path="game/fx.cpp"
        def generate(case, prefix=b""):
            sig={"free":"Recipe()", "arg":"Paint::Recipe(int source)const",
                 "mutable":"Paint::Recipe()"}.get(case,"Paint::Recipe()const")
            src=prefix+("EffectRenderState "+sig+"{return {}; }").encode()
            old=weave(src,path)[1][0]
            self.assertNotIn("frame",old)
            w=Witnesses.__new__(Witnesses)
            first=definition()
            first.update(kind="FUNCTION_DECL" if case=="free" else "CXX_METHOD",
                         body=src.index(b"{"),close=len(src)-1,platforms=["windows"],parameters=[],
                         result=dict(kind="RECORD",size=40,canonical="pal4::portable::EffectRenderState",
                                     const=False,volatile=False))
            other=dict(first,platforms=["android"],result=dict(first["result"]))
            r=other["result"]
            if case=="size":r["size"]=32
            if case=="unknown":first["result"]["size"]=r["size"]=None
            if case=="const":r["const"]=True
            if case=="volatile":r["volatile"]=True
            if case=="kind":other["kind"]="DESTRUCTOR"
            if case=="other":r["canonical"]="other::EffectRenderState"
            if case=="pointer":r["kind"]="POINTER"
            if case=="close":other["close"]-=1
            if case=="parameter":other["parameters"]=[dict(kind="INT")]
            w.sites={old["id"]:dict(source=path,signature=old["signature"],
                     status="relocated-hint" if prefix else "matched",
                     definitionIndices=[0] if case=="single" else [0,1])}
            sha=hashlib.sha256(src).hexdigest()
            w.files={path:dict(sourceHash="" if case=="stale" else sha,definitions=[first,other])}
            frames=SemanticFrames(src,path,{},{"Paint::Recipe":{True}},set(),db=Types(),
                                  witnesses=w,platforms=["windows","android"])
            cpp,rows,_=weave(src,path,frames=frames)
            item=rows[0]
            self.assertEqual(item["id"],old["id"])
            item["contract"]=contract(item)
            self.assertEqual(item["contract"],contract(old))
            if case not in ("ok","unknown"):
                self.assertNotIn("frame",item,case)
                return
            self.assertIn(b"values::effect_state<",cpp)
            self.assertIn(b"enabled(",cpp)
            self.assertNotIn(b"self(this)",cpp)
            self.assertNotIn(b"pal4_args_",cpp)
            self.assertEqual(item["evidence"],"clang-value")
            frame=item["frame"]
            self.assertEqual(frame["parameters"],[])
            self.assertEqual(frame["owner"],"")
            self.assertTrue(frame["replace"])
            self.assertEqual(frame["phases"],["before","around","replace","after"])
            self.assertEqual(frame["valueCodec"],"pal4.effect-render-state/1")
            identity(item)
            fake=dict(item,frame=dict(frame,valueCodec="pal4.effect-render-state/2"))
            identity(fake)
            self.assertNotEqual(frame["fingerprint"],fake["frame"]["fingerprint"])
            return frame["fingerprint"]
        self.assertEqual(generate("ok"),generate("unknown",b"// Moved by a rebuild.\n"))
        for case in ("single","mutable","free","arg","parameter","kind","const","volatile",
                     "pointer","size","other","close","stale"):
            with self.subTest(case=case):
                generate(case)

    def test_registered_tagged_result_only(self):
        from weave.frames import identity
        from native_surface import contract
        path="game/other.cpp"
        for signature in ("CombatViewAction Elsewhere::At(std::uint32_t task) const",
                          "pal4::portable::CombatViewAction Different(std::uint32_t arg)"):
            src=(signature+"{return {}; }").encode()
            old=weave(src,path)[1][0]
            self.assertNotIn("frame",old)
            for case in ("ok","size","const","local","kind","canonical","stale","volatile",
                         "single","old-hash","reference","pointer","close","unknown-size"):
                w=Witnesses.__new__(Witnesses)
                first=definition()
                first.update(kind="CXX_METHOD" if "::At" in signature else "FUNCTION_DECL",
                             body=src.index(b"{"),close=len(src)-1,platforms=["windows"],parameters=[],
                             result=dict(kind="RECORD",size=40,canonical="pal4::portable::CombatViewAction",
                                         const=False,volatile=False))
                other=dict(first,platforms=["android"],result=dict(first["result"]))
                r=other["result"]
                if case=="size":first["result"]["size"]=r["size"]=16
                if case=="unknown-size":first["result"]["size"]=r["size"]=None
                if case=="const":r["const"]=True
                if case=="volatile":r["volatile"]=True
                if case=="local":other["local"]=True
                if case=="kind":other["kind"]="DESTRUCTOR"
                if case=="canonical":r["canonical"]="unregistered::CombatViewAction"
                if case=="reference":r["kind"]="LVALUEREFERENCE"
                if case=="pointer":r["kind"]="POINTER"
                if case=="close":other["close"]-=1
                w.sites={old["id"]:dict(source=path,signature=old["signature"],
                         status="removed" if case=="stale" else "matched",
                         definitionIndices=[0] if case=="single" else [0,1])}
                sha=hashlib.sha256(src).hexdigest()
                w.files={path:dict(sourceHash="" if case=="old-hash" else sha,definitions=[first,other])}
                methods={"Elsewhere::At":{True}}
                frames=SemanticFrames(src,path,{},methods,set(),db=Types(),witnesses=w,platforms=["windows","android"])
                cpp,rows,_=weave(src,path,frames=frames)
                item=rows[0]
                self.assertEqual(item["id"],old["id"])
                item["contract"]=contract(item)
                self.assertEqual(item["contract"],contract(old))
                if case not in ("ok","unknown-size"):
                    self.assertNotIn("frame",item,case)
                    continue
                self.assertIn(b"values::closed_tags<",cpp)
                self.assertIn(b"enabled(",cpp)
                self.assertNotIn(b"self(this)",cpp)
                self.assertNotIn(b"pal4_args_",cpp)
                self.assertEqual(item["evidence"],"clang-value")
                frame=item["frame"]
                self.assertEqual(frame["parameters"],[])
                self.assertEqual(frame["owner"],"")
                self.assertTrue(frame["replace"])
                self.assertEqual(frame["phases"],["before","around","replace","after"])
                self.assertEqual(frame["valueCodec"],"pal4.focus-action/1")
                identity(item)
                fake=dict(item,frame=dict(frame,valueCodec="pal4.vector3/1"))
                identity(fake)
                self.assertNotEqual(frame["fingerprint"],fake["frame"]["fingerprint"])

    def test_rgba8_result_frame(self):
        from weave.frames import identity
        from native_surface import contract
        path="game/color.cpp"
        for argument in ("const float* v", "const std::array<float,4>& v"):
            src=("rw::RGBA Color("+argument+"){return read(v);}").encode()
            old=weave(src,path)[1][0]
            self.assertNotIn("frame",old)
            for case in ("ok","size","cv","partial","kind","canonical","retired","volatile",
                         "one","old-hash","ref","pointer","alias","unknown-size"):
                w=Witnesses.__new__(Witnesses)
                first=definition()
                first.update(kind="FUNCTION_DECL",body=src.index(b"{"),close=len(src)-1,
                             platforms=["windows"],parameters=[],
                             result=dict(kind="RECORD",size=4,canonical="rw::RGBA",const=False,volatile=False))
                other=dict(first,platforms=["android"],result=dict(first["result"]))
                r=other["result"]
                if case=="size":r["size"]=16
                if case=="unknown-size":r["size"]=None  # static_assert still enforces sizeof
                if case=="cv":r["const"]=True
                if case=="volatile":r["volatile"]=True
                if case=="partial":other["close"]-=1
                if case=="kind":other["kind"]="CXX_METHOD"
                if case=="canonical":r["canonical"]="rw::RGBAf"
                if case=="ref":r["kind"]="LVALUEREFERENCE"
                if case=="pointer":r["kind"]="POINTER"
                if case=="alias":r["canonical"]="unrelated::RGBA"
                w.sites={old["id"]:dict(source=path,signature=old["signature"],
                         status="removed" if case=="retired" else "matched",
                         definitionIndices=[0] if case=="one" else [0,1])}
                sha=hashlib.sha256(src).hexdigest()
                w.files={path:dict(sourceHash="" if case=="old-hash" else sha,definitions=[first,other])}
                frames=SemanticFrames(src,path,{},{},set(),db=Types(),witnesses=w,platforms=["windows","android"])
                cpp,rows,_=weave(src,path,frames=frames)
                item=rows[0]
                self.assertEqual(item["id"],old["id"])
                item["contract"]=contract(item)
                self.assertEqual(item["contract"],contract(old))
                if case not in ("ok","unknown-size"):
                    self.assertNotIn("frame",item,case)
                    continue
                self.assertIn(b"values::rgba8<rw::RGBA>",cpp)
                self.assertIn(b"enabled(",cpp)
                self.assertEqual(item["evidence"],"clang-value")
                frame=item["frame"]
                self.assertFalse(any(p["writable"] for p in frame["parameters"]))
                self.assertEqual(frame["owner"],"")
                self.assertTrue(frame["replace"])
                self.assertEqual(frame["phases"],["before","around","replace","after"])
                self.assertEqual(frame["valueCodec"],"pal4.rgba8/1")
                identity(item)
                fake=dict(item,frame=dict(frame,valueCodec="pal4.vector3/1"))
                identity(fake)
                self.assertNotEqual(frame["fingerprint"],fake["frame"]["fingerprint"])

    def test_math_projection_gate(self):
        # Exercise the real dual-witness selector without generating a mirror.
        from types import SimpleNamespace
        path="game/math.cpp"
        for t,route,codec_name in [("rw::V3d","vector3","pal4.vector3/1"),
                                   ("rw::Matrix","affine3","pal4.affine3/1")]:
            src=(t+" Get(){return read();}").encode()
            body=SimpleNamespace(start_byte=src.index(b"{"),end_byte=len(src))
            item={"id":"0123456789abcdef","return":t,"signature":"Get()"}
            w=Witnesses.__new__(Witnesses)
            frames=SemanticFrames(src,path,{},{},set(),db=Types(),witnesses=w,platforms=["windows","android"])
            for case in ("ok","wrong-target","wrong-size","const","alias","cut","single","stale","ptr","kind"):
                first=definition()
                first.update(body=body.start_byte,close=body.end_byte-1,platforms=["windows"],
                             result=dict(kind="RECORD",canonical=t,size=None,const=False,volatile=False))
                other=dict(first,platforms=["android"],result=dict(first["result"]))
                if case=="wrong-target": other["result"]["canonical"]="other::"+t
                if case=="wrong-size": other["result"]["size"]=8
                if case=="const": other["result"]["const"]=True
                if case=="cut": other["close"]-=1
                if case=="single": other["platforms"]=["windows"]
                if case=="kind": other["kind"]="CONSTRUCTOR"
                if case=="ptr": other["result"]["kind"]="POINTER"
                site=dict(source=path,signature=item["signature"],status="matched",definitionIndices=[0,1])
                w.sites={item["id"]:site}
                sha=hashlib.sha256(src).hexdigest() if case!="stale" else ""
                w.files={path:dict(sourceHash=sha,definitions=[first,other])}
                row=dict(item)
                if case=="alias":row["return"]="alias"
                self.assertEqual(frames.projection(row,body),(route,"",codec_name) if case=="ok" else None,case)

    def test_optional_text_requires_both_literal_witnesses(self):
        path="game/test_optional_text.cpp"
        for variant in ["stable","stale","wrong-kind","wrong-char","trait","missing","close","legacy","const"]:
            src=b"std::optional<std::string_view> Find(int i){return use(i);}"
            if variant=="legacy":src=src.replace(b"use(i)",b"std::nullopt")
            row=weave(src,path)[1][0]
            w=Witnesses.__new__(Witnesses)
            first=definition()
            first.update(body=src.index(b"{"),close=len(src)-1,platforms=["windows"],
                         result=dict(kind="RECORD",size=24,canonical="std::optional<std::string_view>",volatile=False))
            other=dict(first,platforms=["android"],result=dict(first["result"],
                       canonical="std::__ndk1::optional<std::__ndk1::basic_string_view<char>>"))
            if variant=="wrong-kind":other["result"]["kind"]="POINTER"
            if variant=="wrong-char":other["result"]["canonical"]="std::optional<std::wstring_view>"
            if variant=="trait":other["result"]["canonical"]="std::optional<std::basic_string_view<char,Custom>>"
            if variant=="missing":other["platforms"]=["windows"]
            if variant=="close":other["close"]-=1
            if variant=="const":other["result"]["const"]=True
            if variant=="legacy":other["result"]=first["result"]
            w.sites={row["id"]:dict(source=path,signature=row["signature"],status="matched",definitionIndices=[0,1])}
            w.files={path:dict(sourceHash="old" if variant=="stale" else hashlib.sha256(src).hexdigest(),definitions=[first,other])}
            frames=SemanticFrames(src,path,{},{},set(),db=Types(),witnesses=w,platforms=["windows","android"])
            code,rows,_=weave(src,path,frames=frames)
            current=rows[0]
            self.assertEqual(current["id"],row["id"])
            self.assertEqual(current["replace"],row["replace"])
            self.assertEqual(b"values::optional_text<std::optional<std::string_view>>(" in code,variant=="stable",variant)
            if variant=="stable":
                f=current["frame"]
                self.assertEqual(f["valueCodec"],"pal4.optional-text/1")
                self.assertTrue(f["replace"])
                self.assertEqual(f["phases"],["before","around","replace","after"])
                self.assertFalse(f["parameters"][0]["writable"])
                self.assertNotIn(b",);",code)
            elif variant=="legacy":
                self.assertEqual(current["frame"]["returnPolicy"],"presence-or-empty")
            else:self.assertNotIn("frame",current)

    def test_nullable_owners_need_explicit_empty_and_both_platforms(self):
        for kind,stmt,android,expected in (
            ("unique_ptr","return nullptr;",True,True),
            ("shared_ptr","if (ok()) return {}; return make();",True,True),
            ("optional","return std::nullopt;",True,True),
            ("optional","return nullptr;",True,False),
            ("shared_ptr","return make();",True,False),
            ("shared_ptr","auto x=[](){return nullptr;};return make();",True,False),
            ("shared_ptr","return nullptr;",False,False),
            ("vector","return {};",True,False)):
            path="game/example.cpp"
            ty="std::"+kind+"<Opaque>"
            src=(ty+" Foo(){"+stmt+"}").encode()
            row=weave(src,path)[1][0]
            w=Witnesses.__new__(Witnesses)
            d=definition()
            d.update(body=src.index(b"{"),close=len(src)-1,parameters=[],
                     result=dict(kind="RECORD",size=16,canonical=ty,volatile=False))
            if not android:d["platforms"]=["windows"]
            w.sites={row["id"]:dict(source=path,signature=row["signature"],status="matched",definitionIndices=[0])}
            w.files={path:dict(sourceHash=hashlib.sha256(src).hexdigest(),definitions=[d])}
            frames=SemanticFrames(src,path,{},{},set(),db=Types(),witnesses=w,platforms=["windows","android"])
            cpp,rows,_=weave(src,path,frames=frames)
            self.assertEqual(b"::nullable_result<" in cpp,expected,(kind,stmt))
            if expected:
                self.assertEqual(rows[0]["frame"]["returnPolicy"],"presence-or-empty")
                self.assertTrue(rows[0]["frame"]["replace"])

    def test_only_actual_returned_argument(self):
        d = definition()
        def allowed(block):
            return permitted_address([d], block, d["parameters"])
        self.assertEqual(allowed(b"{ return &operand; }"), 1)
        self.assertIsNone(allowed(b"{ if(ok)return &operand;return &destination; }"))
        self.assertIsNone(allowed(b"{ if(ok)return &operand;return nullptr; }"))
        self.assertIsNone(allowed(b"{ return &other; }"))
        d["parameters"][1]["pointeeConst"] = True
        self.assertIsNone(allowed(b"{ return &operand; }"))
        d["parameters"][1].update(kind="RECORD", pointeeConst=False)
        self.assertIsNone(allowed(b"{ return &operand; }"))

    def test_exact_witness(self):
        w = Witnesses.__new__(Witnesses)
        d = definition()
        w.sites = {"abc":dict(source="game/x.cpp", signature="Foo()", status="matched", definitionIndices=[0])}
        w.files = {"game/x.cpp":dict(sourceHash="hash", definitions=[d])}
        def find(sha="hash"):
            return w.lookup(dict(id="abc",signature="Foo()"), "game/x.cpp", ["android","windows"],sha,22)
        self.assertEqual(find(), [d])
        self.assertFalse(find("stale"))
        d["platforms"] = ["android"]
        self.assertFalse(find())

    def test_values_are_not_handles(self):
        def accepted(t):
            return codec(t, {"x::Data"}, {"x::Axis"})
        self.assertTrue(accepted("std::optional<std::array<float, 3>>"))
        self.assertTrue(accepted("std::vector<x::Data>"))
        self.assertTrue(accepted("x::Axis"))
        for t in ("std::vector<bool>", "std::shared_ptr<x::Data>", "Data", "T *",
                  "std::array<int,999999>", "std::string_view", "std::vector<const int>"):
            self.assertFalse(accepted(t))

    def test_compatible_extension_only(self):
        old = dict(result="T*", owner="X", parameters=[{"type":"T&"},{"type":"T&"}],
                   phases=["before","after"], replace=False, borrowFrom=[])
        new = dict(old, phases=["before","around","replace","after"], replace=True, borrowFrom=[1])
        self.assertTrue(loan_upgrade(old, new))
        self.assertFalse(loan_upgrade(old, dict(new, owner="Y")))
        self.assertFalse(loan_upgrade(old, dict(new, borrowFrom=[2])))
        self.assertFalse(loan_upgrade(dict(old, borrowFrom=[0]),new))


if __name__ == "__main__":
    unittest.main()
