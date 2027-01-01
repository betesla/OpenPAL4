"""Pure Python regression cases for the semantic evidence join (no compiler)."""
from hashlib import sha256
import unittest
from clang_reconcile import match
from weave import weave


def parse(source):
    omissions=[]
    original,rows,_=weave(source,"game/a.cpp",inspect_skip=lambda n,r:omissions.append((n,r)))
    assert len(omissions)==1, omissions
    node,reason=omissions[0]
    return node,reason,rows,original


def proof(source,node,reason,definition=None,other=None):
    witness=dict(platform="windows",errors=[],definitions=[definition] if definition else [],other=other or [])
    return dict(source="game/a.cpp",sourceHash=sha256(source).hexdigest(),
                bindings={str(node.start_byte):match(source,node,reason,[witness])})


def nested(arg="x", value=0, gap=""):
    source=(gap+"void parent(){auto cb=[](){struct Inner { int f(int "+arg+
            "){return "+arg+"+"+str(value)+";} };};}").encode()
    node,reason,old,_=parse(source)
    body=node.child_by_field_name("body")
    facts=dict(line=node.start_point.row+1,start=node.start_byte,body=body.start_byte,close=body.end_byte-1,
               name="f",kind="CXX_METHOD",type="int (int)",result="int",local=["parent()","(lambda)"],
               scopes=["parent()","(anonymous)","operator()()","Inner"],
               parameters=[[arg,"int",source.index(("int "+arg+")").encode())+4]])
    return source,proof(source,node,reason,facts),old


class SemanticJoin(unittest.TestCase):
    def test_ordinary_identity_and_channels(self):
        src,evidence,before=nested()
        out,after,omitted=weave(src,"game/a.cpp",semantic=evidence)
        self.assertEqual(before,after[:1])
        self.assertEqual(len(after),2)
        self.assertEqual(omitted,[])
        self.assertTrue(after[1]["parameters"][0]["transform"])
        self.assertTrue(after[1]["resultTransform"])
        self.assertIn(b".argument(0u,x)",out)
        self.assertIn(b".result<int>(x+0)",out)
        src2,evidence2,_=nested("input",7,"\n")
        _,two,_=weave(src2,"game/a.cpp",semantic=evidence2)
        self.assertEqual(after[1]["id"],two[1]["id"])
        mirror,rows,_=weave(src,"game/a.cpp",{after[1]["autoId"]:"abcdefabcdef1234"},semantic=evidence)
        self.assertEqual(rows[1]["id"],"abcdefabcdef1234")
        self.assertIn(b"0xabcdefabcdef1234ULL",mirror)

    def test_no_silent_elision_or_stale_offsets(self):
        src,evidence,_=nested()
        with self.assertRaises(ValueError):
            weave(b"\n"+src,"game/a.cpp",semantic=evidence)
        with self.assertRaises(ValueError):
            weave(src,"game/b.cpp",semantic=evidence)
        next(iter(evidence["bindings"].values()))["bodies"]=[1]
        with self.assertRaises(ValueError):
            weave(src,"game/a.cpp",semantic=evidence)
        node,reason,_,_=parse(src)
        with self.assertRaises(ValueError):
            match(src,node,reason,[])
        with self.assertRaises(ValueError):
            match(src,node,reason,[dict(errors=["fatal"],other=[],definitions=[])])

    def test_array_is_not_a_function(self):
        src=b'constexpr unsigned shader[]{\n#include "shader.inc"\n};\n'
        node,reason,_,_=parse(src)
        evidence=proof(src,node,reason,other=[[node.start_byte,node.end_byte,"VAR_DECL","shader"]])
        self.assertEqual(weave(src,"game/a.cpp",semantic=evidence),(src,[],[]))

    def test_try_handler_not_wrapped_as_body(self):
        src=b"void publish() noexcept try { run(); } catch(...) { log(); }"
        node,reason,_,_=parse(src)
        evidence=proof(src,node,reason,dict(line=1,start=0,body=src.index(b"{"),close=src.index(b"}"),
            name="publish",kind="FUNCTION_DECL",type="void () noexcept",result="void",local=[],scopes=[],parameters=[]))
        out,rows,skipped=weave(src,"game/a.cpp",semantic=evidence)
        self.assertFalse(skipped)
        self.assertFalse(rows[0]["replace"])
        self.assertEqual(out.count(b"::weave::Frame"),1)
        self.assertIn(b"catch(...) { log(); }",out)


if __name__=="__main__":
    unittest.main()
