import hashlib,json,subprocess,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from manager import Manager,ManagerError
from block_distribution import verify_index,repair
class Tests(unittest.TestCase):
 def test_signed_index_repair_and_tamper(self):
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp);key=root/'key.pem';sign=Path(__file__).parents[1]/'sign.cjs'
   pub=subprocess.check_output(['node',str(sign),'keygen',str(key)],text=True).strip()
   m=Manager(root/'manager',root/'host');m.trust_author('alice','alice.',pub)
   package=root/'p.p4mod';package.write_bytes(b'package');digest=hashlib.sha256(package.read_bytes()).hexdigest()
   body=b'a'*65536;block=hashlib.sha256(body).hexdigest()
   m._call=lambda op,*args: {'id':'alice.test','digest':digest} if op=='inspect' else {block:len(body)}
   index={'format':1,'package':'alice.test','digest':digest,'blocks':{block:{'size':len(body),'url':'https://example.invalid/store/'+block}}}
   raw=json.dumps(index).encode();signature=subprocess.check_output(['node',str(sign),'sign',str(key)],input=raw);calls=[]
   def download(task,url,expected,size,**kwargs):
    calls.append(url);path=m.root/'downloads'/(expected+'.part');path.write_bytes(body);return path
   m.download_task=download
   with self.assertRaises(ManagerError):repair(m,'alice',package,raw,signature,cancelled=lambda:True)
   self.assertFalse((m._blocks.path/block).exists())
   with patch('block_distribution.shutil.disk_usage') as usage:
    usage.return_value.free=len(body)-1
    with self.assertRaises(ManagerError) as error:repair(m,'alice',package,raw,signature)
    self.assertEqual(error.exception.diagnostic['code'],'stream.space')
    self.assertEqual(calls,[])
   self.assertTrue(repair(m,'alice',package,raw,signature)['verified'])
   self.assertFalse((m.root/'downloads'/(block+'.part')).exists())
   dest=m._blocks.path/block;self.assertEqual(dest.read_bytes(),body)
   repair(m,'alice',package,raw,signature);self.assertEqual(len(calls),1)
   dest.write_bytes(b'x'*len(body));repair(m,'alice',package,raw,signature);self.assertEqual(dest.read_bytes(),body);self.assertEqual(len(calls),2)
   with self.assertRaises(ManagerError):verify_index(m,'alice',package,raw+b' ',signature)
   bad=dict(index);bad['blocks']={};badraw=json.dumps(bad).encode();badsig=subprocess.check_output(['node',str(sign),'sign',str(key)],input=badraw)
   with self.assertRaises(ManagerError):verify_index(m,'alice',package,badraw,badsig)
if __name__=='__main__':unittest.main()
