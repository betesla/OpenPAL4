"""M01 private test fixture. Only accepts one known legacy slot. No game data bundled."""
import struct
import hashlib
import json
from pathlib import Path

PIN = '4cd96e5c27d1426296156027511984abeaee573a5eb0f3e3669409f4e7760317'
ORIGINAL = [
    ('101',2,197,257,33,33,60),('103',1,170,170,35,35,0),
    ('106',1,120,120,145,145,0),('105',1,190,190,40,40,0)]
def need(ok,msg):
    if not ok: raise ValueError(msg)
def sha(file):
    with file.open("rb") as stream: return hashlib.file_digest(stream,"sha256").hexdigest()
def save(file,value):
    with file.open("x",encoding="utf8") as out: json.dump(value,out,ensure_ascii=False,indent=2)
def read(file):return json.loads(file.read_bytes())
def u(data,i):return struct.unpack_from('<I',data,i)[0]
def text(data,i):return data[i+4:i+4+u(data,i)].decode('gbk')
def word(n):return struct.pack('<I',n)
def parse(data,active):
    # NativeGameSaveArchiveBuffer::WritePrefix: marker, 13 u32 words.
    header=4+u(data,0)
    need(text(data,0)=='石沉溪洞' and u(data,header+36)==10600 and u(data,header+48)==1,'not opening slot')
    markers=data.split(word(17)+b'PR_SERIALIZE_FLAG')
    need(len(markers)==5,'expected four PR records')
    records=[];delta=[]
    for i,part in enumerate(markers[1:]):
        def field(name,kind=1):
            key=word(kind)+word(len(name))+name.encode('ascii')
            # BASIC has its own max stats and zero transient HP. Last occurrence = Player.
            j=part.rindex(key)+len(key)
            return text(part,j) if kind==3 else u(part,j)
        role=[field("RA_MODEL",3)]+[field("CA_"+k) for k in ['LEVEL','HP','MAX_HP','MP','MAX_MP','RAGE']]
        eq=[field('ERES_'+k,3) for k in ('WEAPON','HELMENT','CORSELET','LEGHARNESS','ORNAMENT1','ORNAMENT2')]
        need(tuple(role)==ORIGINAL[i] and role[1]==u(data,header+20+4*i),'bad role '+str(i))
        need(eq==(['2 木剑','0...','1 长袍']+['0...']*3 if not i else ['0...']*6),'unexpected stock equipment')
        pos=header+4+i*4
        need(field('InTeam')==u(data,pos)==int(i<active),'header/player mismatch')
        if i:delta.append(pos)
        records.append(dict(id=1001+i,model=role[0],level=role[1],hp=role[2],mp=role[4],rage=role[6],equipment=eq))
    key=word(1)+word(6)+b'InTeam'
    need(data.count(key)==4,'ambiguous InTeam')
    start=0
    for i in range(4):
        start=data.index(key,start)+len(key)
        if i:delta.append(start)
    return records,sorted(delta)
def build(source,dest):
    need(not dest.resolve().is_relative_to(Path(__file__).resolve().parents[5]),'use an external directory')
    need(sha(source)==PIN,'only the pinned lab M01 source is accepted')
    raw=source.read_bytes()
    need(hashlib.sha256(raw).hexdigest()==PIN,'changed fixture')
    records,delta=parse(raw,1)
    data=bytearray(raw)
    for j in delta:
        need(u(data,j)==0,'not a dormant role')
        data[j]=1
    need(len(delta)==6,'incorrect diff size')
    dest.mkdir(parents=True,exist_ok=False)
    slot=dest/'0.dat'
    with slot.open('xb') as f:f.write(data)
    replay=slot.read_bytes()
    need(parse(replay,4)==(records,delta) and len(raw)==len(replay) and
         [i for i,(x,y) in enumerate(zip(raw,replay)) if x!=y]==delta and sha(source)==PIN,'roundtrip mismatch')
    save(dest/'fixture.json',dict(source=PIN,four=sha(slot),roles=records,changedBytes=delta,
        scope="Test-only membership; no natural story progression is implied"))
    return slot
if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser()
    p.add_argument('source',type=Path);p.add_argument('dest',type=Path)
    a=p.parse_args();print(build(a.source,a.dest))
