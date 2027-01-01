"""Proposal trust, optimistic concurrency and graph checks with fake resolver."""
import json,tempfile,unittest,subprocess,sys
from pathlib import Path
from manager import ManagerError,digest,encoded
from live_proposals import preview,commit,archive,writer
from types import SimpleNamespace
from test_manager import FakeManager

class Host(FakeManager):
 def _call(self,op,*args):
  result=super()._call(op,*args)
  if op=="plan":
   profile=json.loads(Path(args[2]).read_bytes());result["lock"]["settings"]=profile.get("settings",{})
   result["lockSha256"]=digest(encoded(result["lock"]))
  return result

class LiveSettingsTest(unittest.TestCase):
 def setUp(self):
  self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);self.path=Path(self.temp.name)
  self.m=Host(self.path/"manager",self.path/"host");self.m.trust_package("author","author.sample","1"*64)
  self.pkg=self.path/"sample.p4mod";self.pkg.write_text(json.dumps({"id":"author.sample","version":"1.0.0","settings":{"gain":{"type":"int","min":0,"max":100,"default":85,"live":True},"frozen":{"type":"bool","default":False}}}))
  self.m.install_batch([{"id":"author.sample","author":"author","path":self.pkg}])
  self.profile={"enabled":["author.sample"]};self.initial=self.m.preview(self.profile);self.m.activate(self.initial)
  self.row=self.m._state()["installed"]["author.sample"]
  self.proposal={"schema":1,"lock":self.initial["plan"]["lock"],"owners":{"author.sample":{"digest":self.row["sha256"],"edits":{"gain":0},"revision":"c"*32}},"revision":"a"*32}
 def test_apply(self):
  root=self.m.root/"generations"/self.m.status()["planned"]
  (root/"live-settings.json").write_text(json.dumps(self.proposal),encoding="utf8")
  store=SimpleNamespace(root=self.path/"engines");path,proposal,candidate=preview(self.m,store)
  with self.assertRaises(ManagerError):self.m.activate(candidate)
  commit(self.m,store,path,proposal,candidate,self.m.activate)
  self.assertEqual(self.m.status()["planned"],Path(candidate["root"]).name)
  self.assertEqual(candidate["plan"]["lock"]["settings"]["author.sample"]["gain"],0)
 def test_multiple_authors_atomic_preview(self):
  self.m.trust_package("author","author.other","1"*64)
  other=self.path/"other.p4mod";other.write_text(json.dumps({"id":"author.other","version":"1.0.0","settings":{"gain":{"type":"int","default":10,"live":True}}}))
  self.m.install_batch([{"id":"author.other","author":"author","path":other}])
  both=self.m.preview({"enabled":["author.sample","author.other"]});self.m.activate(both)
  proposal={"schema":1,"lock":both["plan"]["lock"],"revision":"a"*32,"owners":{
   "author.sample":{"digest":self.row["sha256"],"edits":{"gain":0},"revision":"b"*32},
   "author.other":{"digest":self.m._state()["installed"]["author.other"]["sha256"],"edits":{"gain":20},"revision":"c"*32}}}
  candidate=self.m.preview_live_settings(proposal)
  self.assertEqual(candidate["plan"]["lock"]["settings"],{"author.sample":{"gain":0},"author.other":{"gain":20}})
  broken=json.loads(json.dumps(proposal));broken["owners"]["author.other"]["digest"]="0"*64
  with self.assertRaises(ManagerError):self.m.preview_live_settings(broken)
  self.assertEqual(self.m.status()["planned"],Path(both["root"]).name)
 def test_file_revision_compare_and_commit(self):
  store=SimpleNamespace(root=self.path/"engines")
  root=self.m.root/"generations"/self.m.status()["planned"]
  file=root/"live-settings.json";file.write_text(json.dumps(self.proposal),encoding="utf8")
  path,proposal,candidate=preview(self.m,store)
  changed=dict(proposal,revision="b"*32);file.write_text(json.dumps(changed),encoding="utf8")
  with self.assertRaises(ManagerError):commit(self.m,store,path,proposal,candidate,self.m.activate)
  self.assertTrue(file.exists());self.assertEqual(self.m.status()["planned"],self.initial["root"].split("\\")[-1])
  file.write_text(json.dumps(proposal),encoding="utf8")
  commit(self.m,store,path,proposal,candidate,self.m.activate)
  self.assertFalse(file.exists());self.assertEqual(self.m.status()["planned"],Path(candidate["root"]).name)
 def test_cross_process_writer_exclusion(self):
  root=self.m.root/"generations"/self.m.status()["planned"]
  code="from live_proposals import writer;from pathlib import Path;import sys;\nwith writer(Path(sys.argv[1])): pass"
  with writer(root):
   blocked=subprocess.run([sys.executable,"-B","-c",code,str(root)],capture_output=True)
   self.assertNotEqual(blocked.returncode,0)
  released=subprocess.run([sys.executable,"-B","-c",code,str(root)],capture_output=True)
  self.assertEqual(released.returncode,0,released.stderr.decode(errors="replace"))
 def test_archive_preserves_conflicted_proposal(self):
  store=SimpleNamespace(root=self.path/"engines")
  root=self.m.root/"generations"/self.m.status()["planned"];file=root/"live-settings.json"
  file.write_text(json.dumps(self.proposal),encoding="utf8")
  with self.assertRaises(ManagerError):self.m.activate(self.m.preview(self.profile))
  result=archive(self.m,store,root,self.proposal)
  self.assertFalse(file.exists());self.assertEqual(json.loads(Path(result["archived"]).read_bytes()),self.proposal)
  self.m.activate(self.m.preview(self.profile))
 def test_conflicts_do_not_apply(self):
  for change in ({"owners":{"author.sample":{"digest":"0"*64,"edits":{"gain":0},"revision":"c"*32}}},{"revision":"bad"},{"owners":{"author.sample":{"digest":self.row["sha256"],"edits":{"frozen":True},"revision":"c"*32}}},{"lock":{}}):
   with self.assertRaises(ManagerError):self.m.preview_live_settings(dict(self.proposal,**change))
  pending=self.m.preview_live_settings(self.proposal)
  replacement=self.m.preview(self.profile);self.m.activate(replacement)
  with self.assertRaises(ManagerError):self.m.activate(pending)
  self.assertEqual(self.m.status()["planned"],Path(replacement["root"]).name)
if __name__=="__main__":unittest.main()
