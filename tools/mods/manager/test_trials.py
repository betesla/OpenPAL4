import struct,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from trials import prepare,validate_dat,TrialError,preview
class TrialTests(unittest.TestCase):
    def test_branch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);(root/'library').mkdir();out=root/'branch'
            def host(exe,op,*args):
                if op=='trial-list':return {'trials':[{'package':'demo.a','id':'one','digest':'ab'}]}
                if op=='trial-extract':Path(args[-1]).write_bytes(struct.pack('<i',0)+struct.pack('<13I',*([0]*12+[1])));return {'extracted':True}
                raise AssertionError(op)
            with patch('trials.native',side_effect=host):
                self.assertEqual(prepare('host',root,'demo.a','one',out)['validation']['bytes'],56)
                with self.assertRaises(FileExistsError):prepare('host',root,'demo.a','one',out)
            with self.assertRaises(TrialError):validate_dat(root/'missing.dat')
    def test_preview_signed_selection_and_bounds(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);(root/'library').mkdir()
            def host(exe,op,*args):
                if op=='trial-list':return {'trials':[{'package':'demo.a','id':'one','preview':'content/x.png'}]}
                if op=='trial-preview':
                    Path(args[-1]).write_bytes(b'\x89PNG\r\n\x1a\n'+struct.pack('>I',13)+b'IHDR'+struct.pack('>II',64,32));return {'extracted':True}
                raise AssertionError(op)
            with patch('trials.native',side_effect=host):
                self.assertEqual(preview('host',root,'demo.a','one',root/'preview.png'),root/'preview.png')
                with self.assertRaises(TrialError):preview('host',root,'demo.b','one',root/'other.png')

    def test_bad_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'x.dat';path.write_bytes(b'\xff'*60)
            with self.assertRaises(TrialError):validate_dat(path)
if __name__=='__main__':unittest.main()
