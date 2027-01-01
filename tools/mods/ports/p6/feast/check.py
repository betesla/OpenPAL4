"""Offline verification of every block, model material, channel and role clip."""
from extract import ROOT,OWNER,sha
from pathlib import Path
import struct,json,zlib
import numpy as np

def parts(raw,start,end):
    while start<end:
        tag,length,_=struct.unpack_from('<III',raw,start)
        start+=12
        assert start+length<=end
        yield tag,start,start+length
        start+=length

def dff(raw):
    nodes=[];textures=[]
    def visit(start,end):
        for t,b,e in parts(raw,start,end):
            if t in (0x10,0xe,3,0x1a,0xf,8,7):visit(b,e)
            if t==0x11e and e-b>=20:
                n=struct.unpack_from('<I',raw,b+8)[0]
                if n:nodes.append(n)
            if t==6:
                names=[raw[s:u].split(b'\0')[0].lower().decode('ascii') for tag,s,u in parts(raw,b,e) if tag==2]
                if names and names[0]:textures.append(names)
    visit(0,len(raw))
    return nodes[0],textures

def anm(raw,n):
    assert struct.unpack_from('<I',raw,20)[0]*36+32==len(raw)
    frames=np.frombuffer(raw,offset=32,dtype=[('time','<f4'),('q','<f4',4),('xyz','<f4',3),('prev','<i4')])
    assert np.all(frames['prev'][:n]<=-36)
    assert np.all(frames['prev'][n:]>=0) and not np.any(frames['prev'][n:]%36)
    assert np.max(abs(np.sum(frames['q']**2,axis=1)-1))<.01

def packed(raw,n):
    magic,b,c,a,r=struct.unpack_from('<4s4I',raw)
    assert magic==b'PQ30' and b==n and 0<=r<n
    buf=zlib.decompress(raw[20:])
    assert len(buf)==4*a+28*n+c*(12+8*a)
    ids=np.frombuffer(buf,'<u4',a)
    assert len(set(ids))==len(ids) and max(ids)<n
    bind=np.frombuffer(buf,'<f4',7*n,offset=4*a).reshape(n,7)
    assert np.all(np.isfinite(bind)) and np.max(abs(np.sum(bind[:,:4]**2,axis=1)-1))<.01
    data=np.frombuffer(buf,'u1',offset=4*a+28*n+c*12).reshape(8*a,c)
    q=data.T.copy().view('<u2').reshape(c,a,4).cumsum(axis=0,dtype='<u2').view('<i2').astype('f4')/32767
    assert np.max(abs(np.sum(q*q,axis=2)-1))<.001

def run(root=ROOT):
    project=root/OWNER
    entries=json.loads((project/'mod.json').read_bytes())['resources']
    verified=set()
    def read(k):
        if 'vfs/'+k in entries:return (project/entries['vfs/'+k]).read_bytes()
        desc=json.loads((project/entries['stream/'+k]).read_bytes())
        result=[]
        for digest in desc['chunks']:
            block=(root/'store'/digest).read_bytes()
            assert sha(block)==digest
            verified.add(digest);result.append(block)
        raw=b''.join(result)
        assert len(raw)==desc['size']
        return raw
    doc=json.loads((project/entries['scene/banquet']).read_bytes())
    j=doc['interaction']
    assert len(j['roster'])==160 and len(j['songs'])==5
    issues=[]
    for member in j['roster']:
        model=member['id']
        path=f'scene-assets/{OWNER}/{model}/'
        try:
            n,tex=dff(read(path+'model.dff'))
            for names in tex:
                p=path+'textures/'+names[0]
                if 'stream/'+p+'.dds' in entries:read(p+'.dds')
                else:
                    read(p+'.png')
                    if len(names)>1 and names[1]:read(path+'textures/'+names[1]+'.png')
            anm(read(path+'clips/idle.anm'),n)
            for actor in doc['actors']:
                if actor['id']==model:
                    for clip in actor['clips']:anm(read(path+'clips/'+clip['clip']+'.anm'),n)
            for song in j['songs']:packed(read(path+'clips/'+song['clip']+'.anm'),n)
        except Exception as exc:
            import traceback
            issues.append((model,repr(exc),traceback.extract_tb(exc.__traceback__)[-1].lineno))
    print('issues',len(issues),issues[:10])
    assert not issues
    for k in entries:
        if k.startswith('stream/'):read(k[7:])
    print('Verified',len(verified),'blocks, 160 actors, 800 performances, 5 audio streams.')
if __name__=='__main__':run()
