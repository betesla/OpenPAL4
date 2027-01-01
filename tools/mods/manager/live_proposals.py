"""Exclusive read/review of a game's private live-settings proposal."""
from contextlib import contextmanager
import json,os,stat,threading
from pathlib import Path
from manager import ManagerError
_guard=threading.local()
def guarded(root,revision):
 return getattr(_guard,"value",None)==(Path(root),revision)

@contextmanager
def writer(root):
 root=Path(root)
 if root.is_symlink() or not root.is_dir():raise ManagerError("live.root","Invalid live root")
 path=root/".live-settings.lock"
 flags=os.O_RDWR|os.O_CREAT|getattr(os,"O_NOFOLLOW",0)
 fd=os.open(path,flags,0o600)
 try:
  if not stat.S_ISREG(os.fstat(fd).st_mode):raise ManagerError("live.root","Invalid live lock")
  if os.name=="nt":
   import msvcrt
   if os.fstat(fd).st_size==0:os.write(fd,b"\0")
   os.lseek(fd,0,os.SEEK_SET)
   try:msvcrt.locking(fd,msvcrt.LK_NBLCK,1)
   except OSError as e:raise ManagerError("live.busy","Game is changing settings") from e
  else:
   import fcntl
   try:fcntl.lockf(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
   except OSError as e:raise ManagerError("live.busy","Game is changing settings") from e
  try:yield
  finally:
   if os.name=="nt":os.lseek(fd,0,os.SEEK_SET);msvcrt.locking(fd,msvcrt.LK_UNLCK,1)
   else:fcntl.lockf(fd,fcntl.LOCK_UN)
 finally:os.close(fd)

def read(root):
 file=Path(root)/"live-settings.json"
 if file.is_symlink() or not file.is_file() or not 0<file.stat().st_size<=4*1024*1024:
  raise ManagerError("live.missing","No valid live settings proposal")
 def pairs(items):
  obj={}
  for key,value in items:
   if key in obj:raise ManagerError("live.invalid","Duplicate proposal key")
   obj[key]=value
  return obj
 with file.open("r",encoding="utf8") as stream:return json.load(stream,object_pairs_hook=pairs)

def root_for(manager,store):
 state=manager._state();binding=state.get("binding")
 if binding:
  if binding.get("engineRoot")!=str(store.root):raise ManagerError("live.root","Different engine store")
  branch=binding.get("branch","")
  if not isinstance(branch,str) or len(branch)!=32 or any(x not in "0123456789abcdef" for x in branch):
   raise ManagerError("live.root","Invalid engine branch")
  return store.branches/branch/"mod-root"
 active=state.get("active","")
 if not isinstance(active,str) or not active.startswith("candidate-") or Path(active).name!=active:
  raise ManagerError("live.root","No active generation")
 return manager.root/"generations"/active

def preview(manager,store):
 root=root_for(manager,store)
 with writer(root):proposal=read(root)
 return root,proposal,manager.preview_live_settings(proposal)

def commit(manager,store,root,proposal,candidate,operation):
 with writer(root):
  if root_for(manager,store)!=root or read(root)!=proposal:
   raise ManagerError("live.stale","Proposal changed since preview")
  if getattr(_guard,"value",None) is not None:raise ManagerError("live.busy","Nested live commit")
  _guard.value=(Path(root),proposal["revision"])
  try:result=operation(candidate)
  finally:_guard.value=None
  # A failed cleanup is visible and becomes stale against the new lock; it is
  # never reported as a failed transaction after a successful commit.
  try:(root/"live-settings.json").unlink()
  except OSError:pass
  return result


def archive(manager,store,root,proposal):
 with writer(root):
  if root_for(manager,store)!=root or read(root)!=proposal:
   raise ManagerError("live.stale","Proposal changed since preview")
  revision=proposal.get("revision","")
  if not isinstance(revision,str) or len(revision)!=32 or any(c not in "0123456789abcdef" for c in revision):
   raise ManagerError("live.invalid","Invalid proposal revision")
  folder=manager.root/"live-conflicts";folder.mkdir(exist_ok=True)
  if folder.is_symlink() or not folder.is_dir():raise ManagerError("live.root","Invalid archive directory")
  target=folder/(revision+".json")
  with target.open("xb") as out:
   raw=(root/"live-settings.json").read_bytes();out.write(raw);out.flush();os.fsync(out.fileno())
  (root/"live-settings.json").unlink()
  return {"archived":str(target),"revision":revision}
