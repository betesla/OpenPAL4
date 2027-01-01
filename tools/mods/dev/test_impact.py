import json
from pathlib import Path
import sys
import unittest
from tempfile import TemporaryDirectory

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from capability_hints import infer, declare
from impact import impact
from project import structure


class Contracts(unittest.TestCase):
    def test_post_reload_boundary(self):
        with TemporaryDirectory() as tmp:
            old,new=(Path(tmp)/name for name in ("old","new"))
            def write(root,text,**extra):
                (root/"demo/shaders").mkdir(parents=True,exist_ok=True)
                resources={"render/pass/tint":"shaders/a.glsl",**extra}
                (root/"demo/mod.json").write_text(json.dumps(dict(id="demo",resources=resources)))
                (root/"demo/shaders/a.glsl").write_text(text)
                return dict(sources=str(root),plan={"lock":{"order":["demo"]}},requiresRestart=[])
            a,b=write(old,"valid"),write(new,"compiler checks me")
            self.assertEqual(structure(old,["demo"]),structure(new,["demo"]))
            self.assertEqual(impact(a,b)["boundary"],"safe-point")
            extra={"shader/forward":"shaders/a.glsl"}
            write(new,"changed",**extra)
            self.assertNotEqual(structure(old,["demo"]),structure(new,["demo"]))
            write(old,"valid",**extra)
            self.assertNotEqual(structure(old,["demo"]),structure(new,["demo"]))
            self.assertEqual(impact(a,b)["boundary"],"restart")

    def test_inference_not_permission(self):
        manifest=dict(id="demo",resources={"story/nodes/a":"content/a","view/observer":"content/view"},
                      trials=[{"id":"try"}],requires={"capabilities":["device.input"]})
        files={"content/a":b'{"mode":"after","steps":[{"op":"battle","settlement":{}},{"op":"checkpoint"}]}',
               "content/view":b'{"schema":3,"bindings":[{"id":"zoom"}]}',
               "src/main.ts":b'let action={op:"scene.patch",hide:[]};let settings={viewport:null};'}
        before=json.dumps(manifest)
        old=infer(manifest,files,available={"vk.trial@1"},device=[])
        self.assertEqual(json.dumps(manifest),before)
        self.assertIn("vk.encounter.settle@1",old["missing"])
        self.assertIn("vk.checkpoint.publish@1",old["missing"])
        self.assertIn("vk.story.compose@1",old["missing"])
        self.assertIn("vk.input.action@1",old["missing"])
        self.assertIn("vk.visibility.lease@1",old["missing"])
        self.assertIn("device.input",old["missing"])
        self.assertEqual(old["domains"]["vk.trial@1"],"launcher")
        self.assertEqual(old["degraded"],["vk.viewport.request@1"])
        declare(manifest,old)
        supported=infer(manifest,files,available=old["requires"],device=["device.input"])
        self.assertFalse(supported["undeclared"] or supported["missing"])
        self.assertEqual(supported["degraded"],old["degraded"])

    def test_changes(self):
        manifest=dict(id="demo",resources={"story/nodes/a":"line","view/observer":"eye",
                "vfs/costume.png":"coat.png","render/selection":"post"},trials=[{"preview":"cover.png"}])
        with TemporaryDirectory() as tmp:
            a,b=(Path(tmp)/i for i in ("before","after"))
            def version(root,value):
                p=root/"demo"
                p.mkdir(parents=True)
                (p/"mod.json").write_text(json.dumps(manifest))
                (p/"line").write_text(json.dumps({"steps":[dict(op="dialogue",text=value)]}))
                (p/"cost.ts").write_text("function price(): number {return "+value+";}")
                for f in ("eye","coat.png","cover.png","post"):
                    (p/f).write_text(value)
                return dict(sources=str(root),plan={"lock":{"order":["demo"]}},requiresRestart=[])
            old,new=version(a,"10"),version(b,"17")
            before,after=(structure(i,["demo"]) for i in (a,b))
            new["requiresRestart"]=[k for k in after if before[k]!=after[k]]
            report=impact(old,new)
            self.assertEqual(report["boundary"],"restart")
            self.assertEqual({c["path"].split("/")[-1]:c["boundary"] for c in report["changes"]},
                {"line":"safe-point","eye":"safe-point","cost.ts":"safe-point","cover.png":"immediate",
                 "coat.png":"chapter","post":"restart"})


if __name__=="__main__":
    unittest.main()
