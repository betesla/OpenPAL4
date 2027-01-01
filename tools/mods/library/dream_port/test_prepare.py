import struct,tempfile,unittest
from pathlib import Path
try:
 from .prepare import members
except ImportError:
 from prepare import members

def archive(entries):
 b=bytearray(b'P4MOD1\r\n'+struct.pack('<I',len(entries)))
 for name,data in entries:
  n=name.encode('ascii');b+=struct.pack('<II',len(n),len(data))+n+data
 return bytes(b)+bytes(64)
class SourceArchiveTests(unittest.TestCase):
 def test_members_are_exact(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'x';p.write_bytes(archive([('mod.json',b'{}'),('src/main.ts',b'function')]))
   self.assertEqual(members(p)['src/main.ts'],b'function')
 def test_duplicate_and_traversal(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'x'
   for rows in [[('mod.json',b'a'),('mod.json',b'b')],[('../bad',b'x')]]:
    p.write_bytes(archive(rows))
    with self.assertRaises(ValueError):members(p)
 def test_truncated_and_wrong_magic(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'x';p.write_bytes(archive([('x',b'abc')])[:-2])
   with self.assertRaises(ValueError):members(p)
   p.write_bytes(b'x'*80)
   with self.assertRaises(ValueError):members(p)
if __name__=='__main__':unittest.main()
