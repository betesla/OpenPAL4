import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from prepare import prepare, MEMBERS

class PayloadTests(unittest.TestCase):
    def fixture(self,root):
        cache=root/'cache';cache.mkdir();members=[]
        for name in (*MEMBERS,'arena.p4d'):
            p=cache/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(name.encode())
            members.append({'member':name,'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()})
        m=cache/'manifest.json';m.write_text(json.dumps({'world':'Q01','scene':'Q01','cache_members':members}))
        proof=root/'proof.json';proof.write_text(json.dumps({'passed':True,'manifest_sha256':hashlib.sha256(m.read_bytes()).hexdigest()}))
        runtime=root/'test.nro';runtime.write_bytes(b'\0'*16+b'NRO0'+b'\0'*108)
        return cache,proof,runtime
    def test_description_last_and_local_only(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);a=self.fixture(root);out=root/'out';report=prepare(*a,out)
            self.assertTrue(report['contains_user_assets']);self.assertFalse(report['runtime_release_asset_free'])
            self.assertEqual(len(report['files']),5);self.assertTrue(report['files'][-1]['member'].endswith('/arena.p4d'))
            self.assertEqual(len((out/'romfs/files.txt').read_text().splitlines()),5)
    def test_tampered_cache_produces_no_output(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);cache,proof,runtime=self.fixture(root);(cache/MEMBERS[2]).write_bytes(b'corrupt')
            out=root/'out'
            with self.assertRaisesRegex(ValueError,'Cache'):prepare(cache,proof,runtime,out)
            self.assertFalse(out.exists())
    def test_stale_proof_produces_no_output(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);cache,proof,runtime=self.fixture(root);(cache/'manifest.json').write_text((cache/'manifest.json').read_text()+' ')
            out=root/'out'
            with self.assertRaisesRegex(ValueError,'verification'):prepare(cache,proof,runtime,out)
            self.assertFalse(out.exists())

if __name__=='__main__':unittest.main()
