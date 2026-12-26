import base64, copy, http.client, json, struct, subprocess, sys, tempfile, threading, unittest, uuid, zlib
from contextlib import closing
from pathlib import Path
import receiver

def chunk(k,d):return struct.pack('>I',len(d))+k+d+struct.pack('>I',zlib.crc32(d,zlib.crc32(k)))
def png():return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',2,1,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(b'\0\xff\x00\x00\xff\x00\xff\x00\xff'))+chunk(b'IEND',b'')
def report():return dict(schemaVersion=1,reportId=str(uuid.uuid4()),testerId=str(uuid.uuid4()),nickname='测试员',comment='场景问题',markers=[dict(x=.2,y=.8,label='此处')],screenshotPngBase64=base64.b64encode(png()).decode(),context=dict(platform='Android',version='1',world='M03',scene='1',story=20900,x=0.5))
class FeedbackContextTest(unittest.TestCase):
 def test_linux_feedback(self):
  p=report();p['context']=dict(platform='linux',version='0.1.1',page='title_settings',ui=['title','menu'])
  received,_,_,_=receiver.parse_report(json.dumps(p).encode('utf8'))
  self.assertEqual(received['context'],p['context'])

class FeedbackTest(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory();self.store=receiver.Store(Path(self.tmp.name));self.server=receiver.Server(0,self.store);self.thread=threading.Thread(target=self.server.serve_forever,daemon=True);self.thread.start()
 def tearDown(self):self.server.shutdown();self.server.server_close();self.thread.join();self.tmp.cleanup()
 def post(self,v):
  c=http.client.HTTPConnection('127.0.0.1',self.server.server_port,timeout=4);c.request('POST',receiver.ROUTE,json.dumps(v,ensure_ascii=False).encode('utf8'),{'Content-Type':'application/json'});r=c.getresponse();out=(r.status,json.loads(r.read()));c.close();return out
 def test_roundtrip(self):
  p=report();self.assertEqual(self.post(p),(201,{'reportId':p['reportId']}));self.assertEqual(self.post(p)[0],200);q=copy.deepcopy(p);q['comment']='different';self.assertEqual(self.post(q)[0],409);q['reportId']=str(uuid.uuid4());q['nickname']='新昵称';self.assertEqual(self.post(q)[0],201)
  with closing(self.store.connect()) as db: rows=db.execute('SELECT tester,nickname,metadata,png FROM reports ORDER BY rowid').fetchall()
  self.assertEqual(len(rows),2);self.assertEqual(rows[0][0],rows[1][0]);self.assertEqual(rows[1][1],'新昵称');self.assertEqual(rows[0][3],png());self.assertEqual(json.loads(rows[0][2])['markers'][0]['label'],'此处')
 def test_admin_stats(self):
  p=report();self.assertEqual(self.post(p)[0],201);q=copy.deepcopy(p);q['reportId']=str(uuid.uuid4());q['nickname']='新名称';self.assertEqual(self.post(q)[0],201)
  script=Path(receiver.__file__).resolve()
  output=subprocess.check_output([sys.executable,str(script),'--directory',self.tmp.name,'stats'],text=True,encoding='utf8');data=json.loads(output)
  self.assertEqual((data['reports'],data['testers']),(2,1));self.assertEqual(data['perTester'][0]['nickname'],'新名称');self.assertEqual(data['perTester'][0]['count'],2)
 def test_export(self):
  p=report();p['comment']='<script>alert(1)</script>';p['markers']=[dict(x=0,y=1,label='<img onerror="alert(2)">'),dict(x=1,y=0,label=None)];self.assertEqual(self.post(p)[0],201)
  script=Path(receiver.__file__).resolve();out=Path(self.tmp.name)/'export';cmd=[sys.executable,str(script),'--directory',self.tmp.name,'export',p['reportId'],'--output',str(out)]
  subprocess.run(cmd,check=True,capture_output=True);self.assertEqual((out/'screenshot.png').read_bytes(),png());saved=json.loads((out/'report.json').read_text(encoding='utf8'));self.assertEqual(saved['comment'],p['comment']);page=(out/'index.html').read_text(encoding='utf8');self.assertIn('cx="0.000000" cy="1.000000"',page);self.assertIn('cx="2.000000" cy="0.000000"',page);self.assertNotIn('<script>',page);self.assertNotIn('<img onerror=',page);self.assertIn('&lt;script&gt;',page)
  self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0);self.assertEqual((out/'screenshot.png').read_bytes(),png())
  missing=Path(self.tmp.name)/'missing';bad=[sys.executable,str(script),'--directory',self.tmp.name,'export',str(uuid.uuid4()),'--output',str(missing)];self.assertNotEqual(subprocess.run(bad,capture_output=True).returncode,0);self.assertFalse(missing.exists())
  bad[5]='../../bad';self.assertNotEqual(subprocess.run(bad,capture_output=True).returncode,0);self.assertFalse(missing.exists())
 def test_rejections(self):
  original=report()
  for field,value in [('testerId',str(uuid.uuid1())),('schemaVersion',True),('markers',[dict(x=1.1,y=0)]),('nickname','a'*65),('context',{'x':float('nan')}),('screenshotPngBase64',base64.b64encode(b'not png').decode())]:
   p=copy.deepcopy(original);p[field]=value;self.assertEqual(self.post(p)[0],400,field)
  damaged=bytearray(png());damaged[29]^=1
  for invalid in (damaged,png()[:-12]):
   p=copy.deepcopy(original);p['screenshotPngBase64']=base64.b64encode(invalid).decode();self.assertEqual(self.post(p)[0],400)
  with closing(self.store.connect()) as db:self.assertEqual(db.execute('select count(*) from reports').fetchone()[0],0)
 def test_concurrency(self):
  p=report();results=[];workers=[threading.Thread(target=lambda:results.append(self.post(p)[0])) for _ in range(4)]
  for w in workers:w.start()
  for w in workers:w.join()
  self.assertEqual(sorted(results),[200,200,200,201])
 def test_capacity(self):
  p=report();self.assertEqual(self.post(p)[0],201);old=receiver.MAX_REPORTS;receiver.MAX_REPORTS=1
  try:
   self.assertEqual(self.post(p)[0],200);p['reportId']=str(uuid.uuid4());self.assertEqual(self.post(p)[0],507)
  finally:receiver.MAX_REPORTS=old
if __name__=='__main__':unittest.main()
