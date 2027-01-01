"""No game build necessary. Exercise the P2 -> P3 compatibility exception."""
import copy
import unittest
from compare import abi, identity


def fixture():
    frame=dict(parameters=[dict(type="float&",writable=True)],result="float*",owner="X",
               borrowFrom=[],replace=False,phases=["before","after"])
    row=dict(id="1234567890abcdef",frame=frame,contract=dict(parameters=["float&"],result="float*"),
             sites={},platforms=["android","windows"])
    identity(row)
    prior=dict(functions=[row],types={})
    current=copy.deepcopy(prior)
    changed=current["functions"][0]
    changed["evidence"]="clang-address"
    changed["frame"].update(borrowFrom=[0],replace=True,phases=["before","around","replace","after"],
                            compatibleFingerprints=[frame["fingerprint"]])
    identity(changed)
    return prior,current


class CompareTests(unittest.TestCase):
    def test_legacy_key_required(self):
        old,new=fixture()
        self.assertEqual(abi(old,new),([],["1234567890abcdef"]))
        new["functions"][0]["frame"]["compatibleFingerprints"]=[]
        self.assertTrue(abi(old,new)[0])

    def test_not_a_general_escape_hatch(self):
        old,new=fixture()
        row=new["functions"][0]
        row["frame"]["owner"]="Other"
        identity(row)
        self.assertTrue(abi(old,new)[0])

    def test_platform_and_numeric_channels(self):
        old,new=fixture()
        row=new["functions"][0]
        row["platforms"]=["windows"]
        row["sites"]={"enter":{}}
        self.assertEqual(len(abi(old,new)[0]),2)


if __name__=="__main__":
    unittest.main()
