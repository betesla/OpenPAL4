"""1.4.6 stage-local scenery. New geometry, no extracted stock bitmap or scene."""
import hashlib
import json
import struct
import zlib


def palette():
    # Separate cells survive 128px low-memory filtering. Store PNG deflate blocks
    # explicitly so identical inputs do not depend on the system zlib revision.
    colors = ('301927','522235','793346','974252','bc6352','e9ae64','ffd895','ffedc6',
              '76435a','a86069','cb8873','572d38','53505b','294047','426065','845441')
    rows = []
    for y in range(128):
        row = bytearray([0])
        for x in range(128):
            rgb = bytes.fromhex(colors[(y//32)*4+x//32])
            grain = ((x*83+y*17+x*y*7)%13)-6
            fade = 95+(y%32)//3
            row.extend(max(0,min(255,v*fade//100+grain)) for v in rgb)
        rows.append(row)
    data = b''.join(rows)
    def chunk(tag, body):
        return struct.pack('>I',len(body))+tag+body+struct.pack('>I',zlib.crc32(tag+body))
    body = b'\x78\x01\x01'+struct.pack('<HH',len(data),65535-len(data))+data+struct.pack('>I',zlib.adler32(data))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',128,128,8,2,0,0,0))
            +chunk(b'IDAT',body)+chunk(b'IEND',b''))


def panels():
    # Single rigid clump. Local x/y/z = world (yaw zero). Stock CN11 only
    # models -X and -Z walls, up to y=200. Place the other planes outside.
    result=[]
    def panel(points,col):
        u=(col%4)*32+4;v=(col//4)*32+4
        for i,(a,b,c) in enumerate(points):
            result.append((a,b,c,(u+(24 if i in (1,2) else 0))/128,
                           (v+(24 if i>=2 else 0))/128))
    def wall(axis,plane,left,right,count):
        def rect(x,y,r,t,z,col):
            pts=[(x,y),(r,y),(r,t),(x,t)]
            panel([(plane-z,b,a) if axis==0 else (a,b,plane-z) for a,b in pts],col)
        step=(right-left)/count
        for i in range(count):
            start=left+i*step
            def tile(l,b,r,t,d,c):
                rect(start+l*step,b,start+r*step,t,d,c)
            tile(0,-56,1,221,0,2)
            tile(.03,5,.97,41,1,11)
            tile(.09,9,.91,37,2,3)
            tile(.03,45,.97,159,1,1)
            tile(.07,50,.93,154,2,10 if i%3 else 9)
            # Inlaid lacquer lattice with paper behind each central opening.
            tile(.13,68,.87,138,3,0)
            tile(.16,71,.84,135,4,6 if i%3 else 5)
            for j in range(1,4):
                u=.16+.17*j
                tile(u-.012,71,u+.012,135,5,1)
                tile(.16,70+16*j,.84,72+16*j,5,1)
            for y in (1,42,158,171,202):
                tile(0,y,1,y+6,6,1)
                tile(0,y+3,1,y+4,7,5)
            tile(-.05,-5,.05,208,8,0)
            tile(-.04,0,.035,203,9,3)
            tile(-.033,4,-.021,201,10,4)
            for y in (7,149,182):
                tile(-.06,y,.06,y+5,11,5)
            tile(.06,177,.94,201,2,13)
            tile(.09,180,.91,198,3,14)
            # Hanging red lantern, brass cap, bright ribs and twin tassels.
            if i%2==0:
                tile(.49,126,.51,175,13,0)
                tile(.39,117,.61,144,14,1)
                tile(.35,120,.65,141,15,4)
                tile(.39,121,.61,140,16,5)
                tile(.45,121,.55,140,17,7)
                for y in (116,142):tile(.42,y,.58,y+3,18,5)
                for u in (.46,.52):tile(u,104,u+.02,116,15,4)
    wall(0,338,-538,368,10)
    wall(2,362,-339,340,8)
    # Ensure a complete shell behind the extant set, including open corners.
    for x in (-339,340):
        panel([(x,-56,-540),(x,-56,369),(x,222,369),(x,222,-540)],2)
    for z in (-540,369):
        panel([(-340,-56,z),(340,-56,z),(340,222,z),(-340,222,z)],2)
    for y,c in ((209,11),(-53,8)):
        panel([(-341,y,-541),(341,y,-541),(341,y,370),(-341,y,370)],c)
    for x in range(-320,341,80):
        panel([(x,204,-541),(x+7,204,-541),(x+7,204,370),(x,204,370)],0)
    for z in range(-520,371,80):
        panel([(-341,206,z),(341,206,z),(341,206,z+7),(-341,206,z+7)],1)
    # Side-stair curtain beyond the landing. Performers cross this before
    # their path moves to the hidden reserve, never disappear on a tread.
    def screen(z,y,w,h,x,col):
        panel([(x,y,z),(x,y,z+w),(x,y+h,z+w),(x,y+h,z)],col)
    for i in range(32):
        z=-217+8*i
        screen(z,-2,8,127,216,(2,3,4,3)[i%4])
        screen(z,8,8,2,215,5)
        screen(z,17,8,1,215,5)
        screen(z,92+(i%8-4)**2,8,34,214,1)
    for z in (-219,33):
        screen(z,-2,7,139,212,0)
        screen(z+1,0,3,135,211,4)
    screen(-225,124,272,12,211,1)
    screen(-225,131,272,2,210,5)
    return result


def clump():
    # RW 3.6 rigid prop, same layout as the cup and jug. Both windings;
    # no collision, no animation or skeleton, one indexed material/draw.
    def rw(k,b=b''):return struct.pack('<III',k,len(b),469893221)+b
    def words(*values):return struct.pack('<'+'I'*len(values),*values)
    def st(b):return rw(1,b)
    def text(s):return rw(2,s+b'\0'*(4-len(s)%4))
    verts=panels()
    indices=[base+j for base in range(0,len(verts),4) for j in (0,1,2,0,2,3,2,1,0,3,2,0)]
    n=len(verts)
    if n>=65536 or n%4:raise ValueError('invalid salon vertex count')
    fmt=words(0x1000e,len(indices)//3,n,1)+b'\xff'*(n*4)
    fmt+=b''.join(struct.pack('<ff',*v[3:]) for v in verts)
    fmt+=b''.join(struct.pack('<4H',indices[i+1],indices[i],0,indices[i+2]) for i in range(0,len(indices),3))
    fmt+=struct.pack('<4fII',0,0,0,720,1,0)+b''.join(struct.pack('<3f',*v[:3]) for v in verts)
    ext=rw(3)
    tex=rw(6,st(words(0x1102))+text(b'salon')+text(b'')+ext)
    mat=rw(7,st(words(0,0xffffffff,0,1)+struct.pack('<3f',1,0,1))+tex+ext)
    binmesh=rw(0x50e,words(0,1,len(indices),len(indices),0,*indices))
    geom=rw(15,st(fmt)+rw(8,st(words(1,0xffffffff))+mat)+rw(3,binmesh))
    frame=words(1)+struct.pack('<12fiI',1,0,0,0,1,0,0,0,1,0,0,0,-1,0)
    return rw(16,st(words(1,0,0))+rw(14,st(frame)+ext)+rw(26,st(words(1))+geom)+rw(20,st(words(0,0,5,0))+ext)+ext)


def install(files,manifest):
    resources=manifest['resources']
    scene=json.loads(files[resources['scene/banquet']])
    models=scene['interaction']['models']
    if 'salon' in models:raise ValueError('salon model collision')
    models['salon']=[]
    prefix='vfs/scene-assets/'+manifest['id']+'/salon/'
    for path,raw in (('model.dff',clump()),('textures/salon.png',palette())):
        if prefix+path in resources:raise ValueError('salon resource collision')
        member='content/'+hashlib.sha256(raw).hexdigest()+'.bin'
        files[member]=raw
        resources[prefix+path]=member
    data=json.dumps(scene,ensure_ascii=False,separators=(',',':')).encode('utf8')
    member='content/'+hashlib.sha256(data).hexdigest()+'.json'
    files[member]=data
    resources['scene/banquet']=member
