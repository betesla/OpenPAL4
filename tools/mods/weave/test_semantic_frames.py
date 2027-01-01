"""Regression: movement alone cannot promote an unverified hook to direct replacement."""
from copy import deepcopy
import json
from pathlib import Path
import tempfile
import unittest
from weave.semantic_frames import Witnesses


class IdentityTest(unittest.TestCase):
    def setUp(self):
        self.source="game/a.cpp"
        self.item=dict(id="abcd",signature="int f(int)")
        self.targets=["windows","android"]
        self.defs=[dict(body=125,close=154,literal=True,local=False,functionTry=False,
                        result=dict(volatile=False),platforms=[os]) for os in self.targets]
        site=dict(signature=self.item["signature"],status="relocated-hint",source=self.source,
                  definitionIndices=[0,1])
        doc=dict(format=1,complete=True,translationUnits=[dict(errors=[])],sites={"abcd":site},
                 files={self.source:dict(sourceHash="current",definitions=self.defs)})
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/"current.json"
            path.write_text(json.dumps(doc),encoding="utf8")
            self.proof=Witnesses(path)

    def test_two_targets_and_exact_live_definition(self):
        lookup=self.proof.lookup
        args=[self.item,self.source,self.targets,"current",125]
        self.assertEqual(self.defs,lookup(*args))
        for index,other in [(0,dict(self.item,id="other")),(0,dict(self.item,signature="int f(long)")),
                            (1,"game/b.cpp"),(2,["windows"]),(3,"old"),(4,126)]:
            with self.subTest(index=index,other=other):
                changed=args.copy()
                changed[index]=other
                self.assertEqual([],lookup(*changed))
        for change in [dict(close=155),dict(body=126),dict(platforms=["windows"]),dict(literal=False),
                       dict(local=True),dict(functionTry=True),dict(result=dict(volatile=True))]:
            with self.subTest(change=change):
                proof=deepcopy(self.proof)
                proof.files[self.source]["definitions"][1].update(change)
                self.assertEqual([],proof.lookup(*args))
        self.proof.sites["abcd"]["status"]="ambiguous"
        self.assertEqual([],lookup(*args))
