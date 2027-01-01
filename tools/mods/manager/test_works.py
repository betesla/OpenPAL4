import json, tempfile, unittest
from pathlib import Path
from manager import ManagerError, digest
from test_manager import FakeManager
from works import Works
class Host(FakeManager):
    def _call(self, command, *args):
        data=super()._call(command,*args)
        if command=='inspect': data['digest']=digest(Path(args[0]).read_bytes())
        return data
class Tests(unittest.TestCase):
    def test_work(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);m=Host(root/'manager',root/'host');m.trust_author('alice','alice.','1'*64);w=Works(m)
            ids=['alice.a','alice.b']; declaration={'id':'alice.work','name':'W','members':ids,'families':['actors/106/','actors/107/']}
            def batch(version):
                entries=[];packages=[]
                for index,name in enumerate(ids):
                    f=root/(name+version);f.write_text(json.dumps({'id':name,'version':version,'role':'extension','work':declaration,'resources':{declaration['families'][index]+'x':'content/x'}}));sha=digest(f.read_bytes())
                    packages.append({'id':name,'version':version,'sha256':sha});entries.append({'id':name,'version':version,'sha256':sha,'author':'alice','path':f})
                return {'id':'alice.work','version':version,'packages':packages},entries
            a,entries=batch('1.0.0')
            with self.assertRaises(ManagerError):w.install(a,entries[:1])
            self.assertFalse(m._state()['installed']);w.install(a,entries)
            self.assertEqual(w.families('alice.work'),{'actors/106/':'alice.a','actors/107/':'alice.b'})
            p=w.profile({'base':'world','enabled':[]},'alice.work',True);self.assertEqual(p['enabled'],ids)
            p['resourceFamilies']=w.families('alice.work');self.assertEqual(w.profile(p,'alice.work',False)['resourceFamilies'],{})
            b,entries=batch('2.0.0');w.install(b,entries);w.rollback('alice.work');self.assertEqual(w.describe('alice.work')['work'],a)
            w.rollback('alice.work');self.assertEqual(w.describe('alice.work')['work'],b)
            w.uninstall('alice.work');self.assertEqual(m._state()['installed'],{});self.assertEqual(w.list(),[])
    def test_public_install_enforces_atomic_work_and_idempotence(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);m=Host(root/'manager',root/'host');m.trust_author('alice','alice.','1'*64);w=Works(m)
            ids=['alice.a','alice.b'];decl={'id':'alice.work','name':'W','members':ids,'families':['actors/106/']}
            def entries(version, corrupt=False):
                result=[]
                for name in ids:
                    f=root/(name+version);payload={'id':name,'version':version,'role':'extension','work':decl,'resources':{'actors/106/a':'content/x'}}
                    if corrupt and name==ids[1]: payload.pop('work')
                    f.write_text(json.dumps(payload));result.append({'id':name,'author':'alice','path':f,'version':version,'sha256':digest(f.read_bytes())})
                return result
            one=entries('1.0.0');two=entries('2.0.0')
            with self.assertRaises(ManagerError):m.install_batch(one[:1])
            self.assertFalse(m._state()['installed']);m.install_batch(one)
            self.assertEqual(w.describe('alice.work')['work']['version'],'1.0.0')
            with self.assertRaises(ManagerError):m.uninstall(ids[0])
            with self.assertRaises(ManagerError):m.install_batch(two[:1])
            with self.assertRaises(ManagerError):m.install_batch(entries('3.0.0',True))
            # Simulate a store created before automatic work registration.
            from manager import atomic
            legacy=m._state(); legacy.pop('works'); atomic(m.root/'state.json',legacy)
            with self.assertRaises(ManagerError): m.uninstall(ids[0])
            with self.assertRaises(ManagerError): m.install_batch(two[:1])
            m.install_batch(one)
            m.install_batch(two);before=m._state()['works']['alice.work']['previous']
            m.install_batch(two);self.assertEqual(m._state()['works']['alice.work']['previous'],before)
            w.rollback('alice.work');self.assertEqual(w.describe('alice.work')['work']['version'],'1.0.0')

    def test_profile_removes_qualified_handlers(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);m=Host(root/'m',root/'host');m.trust_author('alice','alice.','1'*64);w=Works(m)
            ids=['alice.a'];decl={'id':'alice.work','name':'W','members':ids,'families':[]}
            f=root/'p';f.write_text(json.dumps({'id':ids[0],'version':'1.0.0','work':decl,'resources':{'ui/a':'content/x'}}))
            m.install_batch([{'id':ids[0],'author':'alice','path':f}])
            p={'base':'world','enabled':ids,'replacements':{'t':'alice.a/handler','u':'alice2.a/handler'},
               'hookOrder':{'alice.a/f':{'before':['other/h']},'world/f':{'before':['alice.a/h','alice2.a/h'],'after':['alice.a/q']}}}
            cleaned=w.profile(p,'alice.work',False)
            self.assertEqual(cleaned['replacements'],{'u':'alice2.a/handler'})
            self.assertEqual(cleaned['hookOrder'],{'world/f':{'before':['alice2.a/h']}})

if __name__=='__main__':unittest.main()
