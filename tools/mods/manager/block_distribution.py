"""Signed external-block index validation and resumable content repair."""
import hashlib, json, os, shutil, subprocess, tempfile, uuid
from pathlib import Path
from urllib.parse import urlsplit
from manager import ManagerError, atomic, file_digest, identity, owns


def verify_index(manager,author,package_file,raw,signature):
    identity(author);record=manager._state()['authors'].get(author)
    if not record:raise ManagerError('trust.unknown','Unknown index author')
    if not isinstance(raw,bytes) or len(raw)>1024*1024 or not isinstance(signature,bytes) or len(signature)!=64:raise ManagerError('stream.index','Invalid signed index size')
    checked=subprocess.run(['node',str(Path(__file__).with_name('verify.cjs')),record['key'],signature.hex()],input=raw,capture_output=True,timeout=30)
    if checked.returncode:raise ManagerError('stream.signature','Block index signature invalid')
    def unique(pairs):
        result=dict(pairs)
        if len(result)!=len(pairs):raise ValueError('duplicate key')
        return result
    try:index=json.loads(raw,object_pairs_hook=unique)
    except (ValueError,UnicodeError) as e:raise ManagerError('stream.index','Invalid block index') from e
    if not isinstance(index,dict) or set(index)!={'format','package','digest','blocks'} or type(index['format']) is not int or index['format']!=1:raise ManagerError('stream.index','Invalid index schema')
    package=identity(index['package'])
    if not owns(record,package):raise ManagerError('trust.unknown','Author does not own package')
    package_file=Path(package_file).resolve(strict=True)
    if file_digest(package_file)!=index['digest']:raise ManagerError('stream.index','Index package digest mismatch')
    with tempfile.TemporaryDirectory(dir=manager.root) as tmp:
        trust=Path(tmp)/'trust.json';atomic(trust,{package:record['key']})
        manifest=manager._call('inspect',package_file,trust)
        lengths=manager._blocks.lengths(manager._call('stream-plan',package_file,trust))
    if manifest.get('id')!=package or manifest.get('digest')!=index['digest']:raise ManagerError('stream.index','Verified package identity mismatch')
    blocks=index['blocks']
    if not isinstance(blocks,dict) or set(blocks)!=set(lengths):raise ManagerError('stream.index','Index differs from signed descriptors')
    for name,size in lengths.items():
        item=blocks[name]
        if not isinstance(item,dict) or set(item)!={'size','url'} or type(item['size']) is not int or item['size']!=size or not isinstance(item['url'],str):
            raise ManagerError('stream.index','Invalid block source',block=name)
        url=urlsplit(item['url'])
        if url.scheme!='https' or not url.hostname or url.username or url.password or url.fragment:
            raise ManagerError('stream.index','Expected credential-free HTTPS block source',block=name)
    return index


def repair(manager,author,package_file,raw,signature,*,cancelled=None,progress=None):
    index=verify_index(manager,author,package_file,raw,signature);store=manager._blocks
    store.path.mkdir(exist_ok=True);store._stat(store.path,directory=True)
    completed=0
    for name,item in sorted(index['blocks'].items()):
        if cancelled and cancelled():raise ManagerError('install.cancelled','Block download paused')
        size=item['size'];dest=store.path/name
        try:
            store._read(dest,size,cached=False);completed+=1
            if progress:progress(completed,len(index['blocks']))
            continue
        except FileNotFoundError:pass
        except ManagerError as e:
            if e.diagnostic['code'] not in ('stream.length','stream.digest'):raise
        # Do not start the transfer if even one verified replacement will not fit.
        # A changed mirror URL must not collide with a paused task for this digest.
        if shutil.disk_usage(store.path).free < size:
            raise ManagerError('stream.space','Insufficient space',required=size)
        task = hashlib.sha256((name+"\n"+item["url"]).encode("utf8")).hexdigest()
        path=manager.download_task('block-'+task[:48],item['url'],name,size,cancelled=cancelled)
        info=store._stat(path)
        with path.open('rb') as source:
            if not os.path.samestat(info,os.fstat(source.fileno())):raise ManagerError('stream.file','Download changed while opening')
            data=source.read(size+1)
        if store._stamp(store._stat(path))!=store._stamp(info):raise ManagerError('stream.file','Download changed while reading')
        if len(data)!=size or hashlib.sha256(data).hexdigest()!=name:raise ManagerError('stream.digest','Downloaded block invalid',block=name)
        if shutil.disk_usage(store.path).free<size:raise ManagerError('stream.space','Insufficient space',required=size)
        with manager._writer():
            if os.path.lexists(dest):store._stat(dest)
            temp=store.path/('.incoming-'+uuid.uuid4().hex)
            try:
                with temp.open('xb') as f:f.write(data);f.flush();os.fsync(f.fileno())
                if cancelled and cancelled():raise ManagerError('install.cancelled','Block download paused')
                os.replace(temp,dest);store.verified.pop(name,None)
                store._read(dest,size,cached=True)
            finally:temp.unlink(missing_ok=True)
            # Keep a partial file for retry on failures, but not a second copy of
            # every successfully published media block. Never remove caller paths.
            if path == manager.root / "downloads" / (name+".part"):
                try:
                    if store._stamp(store._stat(path)) == store._stamp(info):
                        path.unlink()
                except OSError:
                    pass
        completed+=1
        if progress:progress(completed,len(index['blocks']))
    return {'package':index['package'],'blocks':completed,'verified':True}
