"""Private upgraded package, reuse exact stage store. No changes in the first generation."""
import math,struct,zlib,json,shutil,subprocess,sys
from extract import Local,RELEASES,OWNER,ROOT,sha,write
from pack import KEY,HOST,KEY_SCENE,TOOLS,Project
from check import parts,anm

OUT=ROOT.with_name("feast3")

def png(bgra):
    def chunk(tag,b):
        return struct.pack(">I",len(b))+tag+b+struct.pack(">I",zlib.crc32(tag+b))
    rgba=bytearray(bgra)
    rgba[0::4]=bgra[2::4]
    rgba[2::4]=bgra[0::4]
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",64,64,8,6,0,0,0))+
            chunk(b"IDAT",zlib.compress(b"".join(b"\0"+rgba[i:i+256] for i in range(0,len(rgba),256))))+chunk(b"IEND",b""))

def rigid(vertices,name):
    def rw(t,payload=b''):
        return struct.pack("<III",t,len(payload),469893221)+payload
    def words(*x):return struct.pack("<"+"I"*len(x),*x)
    def st(b):return rw(1,b)
    ext=rw(3)
    n=len(vertices)
    assert n%3==0 and n<65536
    radius=max(math.dist((0,0,0),v[:3]) for v in vertices)
    assert .1<radius<16 and all(-.05<=val<=1.05 for v in vertices for val in v[3:])
    fmt=words(0x1000e,n//3,n,1)
    fmt+=bytes([255])*(4*n)+b''.join(struct.pack('<ff',*v[3:]) for v in vertices)
    fmt+=b''.join(struct.pack('<4H',i+1,i,0,i+2) for i in range(0,n,3))
    fmt+=struct.pack('<4fII',0,0,0,radius,1,0)+b''.join(struct.pack('<3f',*v[:3]) for v in vertices)
    def text(s):return rw(2,s+b'\0'*(4-len(s)%4))
    tex=rw(6,st(words(0x1102))+text(name.encode())+text(b'')+ext)
    mat=rw(7,st(words(0,0xffffffff,0,1)+struct.pack('<3f',1,0,1))+tex+ext)
    # The Vulkan native actor requires a material-indexed BinMesh even
    # for a single rigid triangle list. RW triangle words use B,A,M,C;
    # BinMesh uses the direct A,B,C order, 32-bit indices, slot zero.
    binmesh=rw(0x50e,words(0,1,n,n,0,*range(n)))
    mesh=rw(0xf,st(fmt)+rw(8,st(words(1,0xffffffff))+mat)+rw(3,binmesh))
    frame=words(1)+struct.pack('<12fiI',1,0,0,0,1,0,0,0,1,0,0,0,-1,0)
    return rw(16,st(words(1,0,0))+rw(14,st(frame)+ext)+rw(26,st(words(1))+mesh)+rw(20,st(words(0,0,5,0))+ext)+ext)

def check_rigid(raw,name,expected):
    # Validate the actual serialized clump, not just its source geometry.
    def chunks(buf):
        result={}
        for tag,b,e in parts(buf,0,len(buf)):
            assert tag not in result and e<=len(buf)
            result[tag]=buf[b:e]
        return result
    def words(buf,n):return struct.unpack_from('<'+'I'*n,buf)
    clump=chunks(chunks(raw)[16])
    assert set(clump)=={1,14,26,20,3} and words(clump[1],3)==(1,0,0)
    assert words(chunks(clump[20])[1],4)==(0,0,5,0)
    frame=chunks(clump[14])[1]
    assert len(frame)==60 and words(frame,1)==(1,) and words(frame[52:],1)==(0xffffffff,)
    group=chunks(clump[26])
    assert words(group[1],1)==(1,)
    geometry=chunks(group[15])
    header=geometry[1]
    assert words(header,4)==(0x1000e,expected//3,expected,1)
    mats=chunks(geometry[8])
    assert words(mats[1],2)==(1,0xffffffff)
    material=chunks(mats[7])
    assert words(material[1],4)==(0,0xffffffff,0,1)
    texture=material[6]
    assert [texture[b:e].rstrip(b'\0') for k,b,e in parts(texture,0,len(texture)) if k==2]==[name.encode(),b'']
    payload=chunks(geometry[3])[0x50e]
    assert words(payload,5)==(0,1,expected,expected,0) and len(payload)==20+4*expected
    offset=16+12*expected
    indices=[]
    for i in range(expected//3):
        b,a,slot,c=struct.unpack_from('<4H',header,offset+i*8)
        assert slot==0
        indices.extend((a,b,c))
    assert tuple(indices)==words(payload[20:],expected)==tuple(range(expected))
    morph=offset+8*(expected//3)
    assert len(header)==morph+24+expected*12 and words(header[morph+16:],2)==(1,0)
    print('Verified rigid DFF',name,'vertices',expected,'triangles',expected//3,'slot 0')

def wrist(dff):
    def walk(start,end):
        for tag,b,e in parts(dff,start,end):
            if tag in (16,14,3):yield from walk(b,e)
            if tag==0x11e and e-b>=20:
                count=struct.unpack_from('<I',dff,b+8)[0]
                if count:yield [struct.unpack_from('<I',dff,b+20+12*i)[0] for i in range(count)]
    return next(walk(0,len(dff))).index(1058)

def build():
    stage,cast=Local(RELEASES,'stage'),Local(RELEASES,'cast')
    previous=ROOT/OWNER
    doc=json.loads((previous/'mod.json').read_bytes())
    out=OUT
    out.mkdir(exist_ok=True)
    if (out/OWNER).exists():
        import time
        (out/OWNER).rename(out/('previous-'+str(time.time_ns())))
    p=Project(out,OWNER)
    p.manifest={**doc,'version':'1.2.11','resources':{}}
    j=json.loads((previous/doc['resources'][KEY_SCENE]).read_bytes())
    # RW spotFor rotates about Z=-89 and selects an X centre per mat.
    j['interaction']['stage']=[0,-38.88,-89]
    j['interaction']['near']=89
    for camera in [j['camera']]+[song['camera'] for song in j['interaction']['songs']]:
        for key in camera:
            for k in (3,6):key[k]=round(key[k]-89,5)
    p.add(KEY_SCENE,j)
    for k,v in doc['resources'].items():
        if k!=KEY_SCENE:p.add(k,(previous/v).read_bytes())
    prefix='vfs/scene-assets/'+OWNER+'/'
    for row in json.loads((ROOT/'assets.json').read_bytes())['rows']:
        alias=row[2]
        raw=bytearray(cast.read(f'gamedata/PALActor/{alias}/C02.anm'))
        for i in range(64,len(raw),36):
            if struct.unpack_from('<i',raw,i)[0]==-1:struct.pack_into('<i',raw,i,-36)
        anm(raw,int(row[5]))
        p.add(prefix+alias.lower()+'/clips/walk.anm',bytes(raw))
    # Exact, immutable data arrays generated by the publisher's props.py.
    # The two source archives are pinned by manifest + P256, and this member
    # by its digest. Read data, never load code. No executable is distributed.
    blob=stage.read('bin/dance_springs.dll')
    props=[]
    for name,role,start,n,index,texture,tilt in [
            ('cup','DTH',0x8a6a0,84,0x8ad30,0x8add8,-.52),
            ('jug','DAI',0x8edd8,630,0x91f10,0x92400,1.42)]:
        assert tuple(range(n))==struct.unpack_from(f'<{n}H',blob,index)
        vertices=list(struct.iter_unpack('<5f',blob[start:start+n*20]))
        assert abs(min(x[1] for x in vertices))<.001
        model=rigid(vertices,name)
        check_rigid(model,name,n)
        p.add(prefix+name+'/model.dff',model)
        p.add(prefix+name+'/textures/'+name+'.png',png(blob[texture:texture+16384]))
        bone=wrist(cast.read(f'gamedata/PALActor/{role}/{role}.dff'))
        props.append(dict(model='asset:'+name,wrist=bone,tilt=tilt))
    p.add('venue/staging/banquet',dict(schema=1,lane=[198,1.11,110.3],speed=45,interval=1.03,
                                      walk='walk',offsets=[8,-30,8,-30],props=props))
    p.save((previous/'src/main.ts').read_text('utf8'))
    lib=out/'library'
    lib.mkdir(exist_ok=True)
    file=lib/(OWNER+'.p4mod')
    subprocess.run([sys.executable,'-B',TOOLS/'build.py',p.dir,file,'--host',HOST,'--key',KEY],check=True,stdout=subprocess.DEVNULL)
    if file.stat().st_size>=64<<20:raise ValueError('oversized package')
    for k in ('profile.json','trust.json','library/pal4.base.p4mod'):shutil.copyfile(ROOT/k,out/k)
    write(out/'sources.json',dict(props=props,cast=cast.receipt,stage=stage.receipt))
    print(out,file.stat().st_size,sha(file.read_bytes()),props)

if __name__=='__main__':build()
