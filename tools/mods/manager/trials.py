"""Signed trial selection and independent PC save branch (no player launch)."""
import hashlib, json, os, re, shutil, struct, subprocess
from pathlib import Path

class TrialError(ValueError): pass

def native(host, *args):
    p=subprocess.run([str(host),*map(str,args)],capture_output=True,text=True,encoding='utf8',timeout=120)
    try: result=json.loads(p.stdout)
    except ValueError as e: raise TrialError('Invalid native host response') from e
    if p.returncode or not result.get('ok'): raise TrialError(str(result.get('error','Native host failed')))
    return result['data']

def validate_dat(path):
    if path.is_symlink() or not path.is_file(): raise TrialError('Expected a private regular DAT')
    size=path.stat().st_size
    if size<56 or size>64*1024*1024: raise TrialError('Invalid DAT size')
    with path.open('rb') as f:
        marker=struct.unpack('<i',f.read(4))[0]
        if marker<0 or marker>4096 or 4+marker+52>size: raise TrialError('Invalid DAT marker')
        f.seek(4+marker);words=struct.unpack('<13I',f.read(52))
        if words[12]!=1: raise TrialError('Unsupported DAT header version')
    with path.open('rb') as stream: digest=hashlib.file_digest(stream,'sha256').hexdigest()
    return {'bytes':size,'sha256':digest}

def choices(host,root):
    root=Path(root).resolve(strict=True)
    return native(host,'trial-list',root/'library',root/'trust.json',root/'profile.json',root/'lock.json')['trials']

def prepare(host,root,package,trial,output):
    root=Path(root).resolve(strict=True);output=Path(output).absolute()
    rows=choices(host,root); matches=[r for r in rows if r['package']==package and r['id']==trial]
    if len(matches)!=1:raise TrialError('Trial unavailable in active lock')
    output.mkdir(parents=True,exist_ok=False)
    try:
        save=output/'save';save.mkdir();dest=save/'0.dat'
        native(host,'trial-extract',root/'library',root/'trust.json',root/'profile.json',root/'lock.json',package,trial,dest)
        validated=validate_dat(dest)
        result={'package':package,'trial':trial,'packageDigest':matches[0]['digest'],'save':str(dest),'validation':validated,
                'validationScope':'bounded DAT header only; game validates complete save on load'}
        (output/'trial.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf8')
        return result
    except BaseException:
        shutil.rmtree(output);raise


def preview(host,root,package,trial,destination):
    root=Path(root).resolve(strict=True); destination=Path(destination)
    rows=choices(host,root)
    matches=[r for r in rows if r['package']==package and r['id']==trial and r.get('preview')]
    if len(matches)!=1: raise TrialError('Signed trial preview unavailable')
    native(host,'trial-preview',root/'library',root/'trust.json',root/'profile.json',root/'lock.json',package,trial,destination)
    if destination.is_symlink() or destination.stat().st_size>8*1024*1024: raise TrialError('Invalid preview image')
    with destination.open('rb') as src:
        header=src.read(24)
        if len(header)!=24 or header[:8]!=b'\x89PNG\r\n\x1a\n' or header[12:16]!=b'IHDR':raise TrialError('Expected PNG preview')
        width,height=struct.unpack('>II',header[16:24])
        if not width or not height or width>4096 or height>4096 or width*height>16000000:raise TrialError('Preview dimensions exceed limit')
    return destination
