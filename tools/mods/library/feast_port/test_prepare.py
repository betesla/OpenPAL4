import hashlib,json,struct,tempfile,unittest
from pathlib import Path
try:
 from .prepare import members,transform,enhance,upgrade_controls,ID,seated_anm
except ImportError:
 from prepare import members,transform,enhance,upgrade_controls,ID,seated_anm

def sample_anm():
 return struct.pack('<7If',27,20+36*266,0,256,1,266,0,1.)+b''.join(
  struct.pack('<8fi',float(i>=133),0,0,0,1,0,0,0,-1 if i<133 else 36*(i-133)) for i in range(266))

def archive(entries):
 b=bytearray(b'P4MOD1\r\n'+struct.pack('<I',len(entries)))
 for name,data in entries:
  n=name.encode('ascii');b+=struct.pack('<II',len(n),len(data))+n+data
 return bytes(b)+bytes(64)
class FeastConversionTests(unittest.TestCase):
 def test_archive_exact_and_unsafe(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'input';p.write_bytes(archive([('mod.json',b'{}'),('src/main.ts',b'a')]))
   self.assertEqual(members(p)['src/main.ts'],b'a')
   for entries in [[('../bad',b'a')],[('same',b'a'),('same',b'b')]]:
    p.write_bytes(archive(entries))
    with self.assertRaises(ValueError):members(p)
 def test_seated_offsets_only(self):
  raw=sample_anm()
  fixed=seated_anm(raw)
  self.assertEqual(fixed,seated_anm(fixed))
  self.assertEqual(fixed[:32],raw[:32])
  self.assertEqual(fixed[32+133*36:],raw[32+133*36:])
  for i in range(133):
   off=32+36*i
   self.assertEqual(fixed[off:off+32],raw[off:off+32])
   self.assertEqual(struct.unpack_from('<i',fixed,off+32)[0],-36)
  self.assertEqual(next(i for i in range(266) if int(struct.unpack_from('<i',fixed,64+i*36)[0]/36)==0),133)
  for off,value in ((16,3),(20,265),(64,0),(64,-108),(64+133*36,-1),(64+134*36,0),(64+134*36,37),(64+134*36,36*135)):
   bad=bytearray(raw);struct.pack_into('<i',bad,off,value)
   with self.assertRaises(ValueError):seated_anm(bad)
  with self.assertRaises(ValueError):seated_anm(raw[:-1])

 def test_truncated_archive(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'input';p.write_bytes(archive([('x',b'abc')])[:-2])
   with self.assertRaises(ValueError):members(p)
 def test_seated_roles_and_preserved_audio(self):
  with tempfile.TemporaryDirectory() as d:
   root=Path(d);records=[]
   for model in ('DFV','DTV'):
    names=[model+'.dff']+[model+'_'+str(i)+'.png' for i in range(1,6)]+[x+'.anm' for x in ('C16','C19','C21')]
    for name in names:
     path='gamedata/PALActor/'+model+'/'+name;raw=sample_anm() if name in ("C19.anm","C21.anm") else (model+name).encode();f=root/path;f.parent.mkdir(parents=True,exist_ok=True);f.write_bytes(raw)
     records.append({'path':path,'size':len(raw),'sha256':hashlib.sha256(raw).hexdigest()})
   notice='gamedata/DanceNotices/nlohmann-json.txt';data=b'notice';q=root/notice;q.parent.mkdir(parents=True,exist_ok=True);q.write_bytes(data);records.append({'path':notice,'size':len(data),'sha256':hashlib.sha256(data).hexdigest()})
   (root/'mod.json').write_text(json.dumps({'files':records}))
   scene={'interaction':{'models':{},'preload':{}}};code="\n".join(["paid:0,tips:0,line:[],bag:[],picks:[],closing:false,busy:false,guestSeat:-1,retiring:[],ready:0});", "send('scene.spawn',{actors,absolute:true,...plan});", "button(0,s.paused?'继续':'暂停');button(1,'撒钱');button(2,s.closing?'确认停':'停曲');button(3,'账单');","const actors:any[]=[role('viewer',venue.host,seat(),'c16')];","send('scene.patch',{hide});","}else if(k===14){s.eyes=!s.eyes;camera();}","s.full=false;play('viewer','c19');attach(0,'viewer');","play('viewer','c21');","from:{role:'viewer',bone:staging.props[0].wrist}"])
   files={'content/scene.json':json.dumps(scene).encode(),'src/main.ts':code.encode()};m={'entry':'src/main.ts','version':'1.4.4','resources':{'scene/banquet':'content/scene.json'}}
   blocks=enhance(files,m,root,lambda scene,installed,signed:scene["interaction"].update(poseProfiles={}));self.assertEqual(len(m['resources']),20);self.assertTrue(blocks)
   self.assertIn(hashlib.sha256(seated_anm(sample_anm())).hexdigest(),blocks)
   self.assertNotIn(hashlib.sha256(sample_anm()).hexdigest(),blocks)
   body=files['src/main.ts'].decode();self.assertIn("role('viewer','dfv'",body);self.assertIn("role:'viewer3',hidden:s.eyes",body)
   self.assertNotIn('audio.pause',body)
   self.assertIn("send('audio.gain',{percent:s.volume})",body)
   self.assertIn("send('actor.spring',{strength:s.strength})",body)
   self.assertIn("button(16,'摆动−',7)",body)
 def test_cameras(self):
  if __package__:from . import seat_camera as cam
  else:import seat_camera as cam
  old='\n'.join([cam.REST,cam.OLD,cam.MODE,cam.TOGGLE])
  new=cam.revise(old)
  self.assertNotIn('z-sign*124',new)
  self.assertIn('if(!performing)s.eyes=true',new)
  self.assertIn('eye[2]-22*sign',new)
  self.assertIn('sign*52',new)
  with self.assertRaises(ValueError):cam.revise(new)
  with self.assertRaises(ValueError):cam.revise(old+cam.REST)
 def test_salon(self):
  if __package__:from . import salon
  else:import salon
  import struct
  m={'id':ID,'resources':{'scene/banquet':'scene'}}
  f={'scene':b'{"interaction":{"models":{}}}'}
  salon.install(f,m)
  r=m['resources'];prefix='vfs/scene-assets/'+ID+'/salon/'
  self.assertEqual(json.loads(f[r['scene/banquet']])['interaction']['models']['salon'],[])
  d=f[r[prefix+'model.dff']]
  self.assertEqual(struct.unpack_from('<II',d),(16,len(d)-12))
  self.assertEqual(d,salon.clump())
  self.assertTrue(f[r[prefix+'textures/salon.png']].startswith(b'\x89PNG'))
  self.assertTrue(all(-721<x<721 and -721<y<721 and -721<z<721 and 0<u<1 and 0<v<1
                      for x,y,z,u,v in salon.panels()))
  with self.assertRaises(ValueError):salon.install(f,m)
 def test_formal_id_and_credits(self):
  old=b'old credits';new=b'new credits';oldhash=hashlib.sha256(old).hexdigest()
  source={'author':'author','name':'name','version':'1.2.9','sha256':'x','sourceKey':'y','feed':'z','feedSha256':'f'}
  m={'id':'local.feast','version':'1.4.0','resources':{'notices/feast/21':'content/old.bin','stream/scene-assets/local.feast/a/model.dff':'content/model.json'}}
  files={'mod.json':json.dumps(m).encode(),'content/old.bin':old};out,key=transform(files,source,new,oldhash)
  self.assertEqual(out['id'],ID);self.assertEqual(out['version'],'1.4.7');self.assertEqual(out['legacyPortResourceSourceVersion'],'1.2.8')
  self.assertEqual(out['settings']['music_volume']['default'],85)
  self.assertEqual(out['settings']['strength']['default'],100)
  self.assertTrue(out['settings']['strength']['live'] and out['settings']['music_volume']['live'])
  self.assertIn('vk.scene.audio_gain@1',out['requires']['capabilities'])
  self.assertIn('stream/scene-assets/'+ID+'/a/model.dff',out['resources']);self.assertEqual(key,'notices/feast/21')
  self.assertEqual(out['resources'][key],'content/'+hashlib.sha256(new).hexdigest()+'.bin')
  with self.assertRaises(ValueError):transform(files,source,new,'0'*64)
if __name__=='__main__':unittest.main()
