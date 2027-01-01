"""Serial offline conversion. Use only the user's pinned local edition. No DLL or script execution."""
import csv,sys,struct,zlib,collections
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[1]/'events'))
from port import Release,sha,write
from dance import expand,camera
OWNER='local.feast'
ROOT=Path('I:/PAL4/objs/mod-s4/p6/feast')
RELEASES=Path('I:/PAL4/舞台MOD/花间宴-1.2.8')
SOURCE=Path('I:/PAL4/Mods/LM107/all26/release/host-v2/source/content/beifeng7p.dance_stage')

class Local(Release):
    def read(self,path):
        row=self.files[path]
        if self.archive.getinfo(path).file_size!=row['size'] or not 0<row['size']<=16<<20: raise ValueError(path)
        raw=self.archive.read(path)
        if sha(raw)!=row['sha256']: raise ValueError(path)
        self.receipt['members'][path]=row['sha256']
        return raw

def convert(raw,bones):
    magic,b,count,a,r,g=struct.unpack_from('<4s5I',raw)
    if not(magic==b'DNC4' and b==bones and 0<=r<b<=256 and 0<a<=b and 3<=count<=7200 and g<=b and
           len(raw)==60+struct.unpack_from('<I',raw,56)[0]): raise ValueError((bones,b,count,a,r,g))
    body=expand(raw[60:],b*36+g*12+a*4+count*(12+8*a))[b*8+g*12:]
    ids=struct.unpack_from(f'<{a}I',body)
    if max(ids)>=b or len(set(ids))!=a: raise ValueError(ids)
    return struct.pack('<4s4I',b'PQ30',b,count,a,r)+zlib.compress(body,2),(count-1)/30

def extract(root=ROOT,releases=RELEASES,source=SOURCE):
    store=root/'store'
    store.mkdir(parents=True,exist_ok=True)
    desc={}
    def add(path,data):
        chunks=[]
        width=4<<20
        for start in range(0,len(data),width):
            raw=data[start:start+width]
            digest=sha(raw)
            file=store/digest
            if not file.exists() or sha(file.read_bytes())!=digest:file.write_bytes(raw)
            chunks.append(digest)
        key='stream/'+path.lower()
        if key in desc:raise ValueError(path)
        desc[key]=dict(schema=1,size=len(data),chunkSize=width,chunks=chunks)
    stage,cast=Local(releases,'stage'),Local(releases,'cast')
    rows=list(csv.reader((source/'cast.csv').read_text('utf-8-sig').splitlines()))[1:]
    assert len(rows)==160
    durations={}
    for idx,(_,model,alias,name,_,bones,*_) in enumerate(rows,1):
        folder='gamedata/PALActor/'+alias+'/'
        prefix='scene-assets/'+OWNER+'/'+alias+'/'
        add(prefix+'model.dff',cast.read(folder+alias+'.dff'))
        for path in sorted(cast.files):
            if path.startswith(folder) and path.lower().endswith(('.png','.dds')):
                add(prefix+'textures/'+path.split('/')[-1],cast.read(path))
        add(prefix+'clips/idle.anm',cast.read(folder+'C01.anm'))
        for song in range(5):
            raw,duration=convert(stage.read(f'gamedata/DanceBank/{idx}_{song}.dma'),int(bones))
            assert durations.setdefault(song,duration)==duration
            add(prefix+f'clips/dance{song}.anm',raw)
        if idx%20==0: print(idx,flush=True)
    tracks=[]
    for i,name in enumerate(['桃源恋歌','极乐净土','茉莉小调','灯市踏歌','WAVEFILE']):
        audio=f'dnc_00{i+1}'
        add('scene-audio/'+OWNER+'/'+audio+'.mp3',stage.read(f'gamedata/DanceAudio/{audio}.mp3'))
        poses=camera(stage.read(f'gamedata/editData/scene/Q04/CN11/V0{i}.cam'),durations[i])
        tracks.append(dict(name=name,audio=audio,clip='dance'+str(i),duration=durations[i],
                           camera=[[round(v,5) for v in frame] for frame in poses]))
    for path in stage.files:
        if path.startswith('gamedata/DanceNotices/'):
            out=root/'notices'/path[9:]
            out.parent.mkdir(parents=True,exist_ok=True)
            out.write_bytes(stage.read(path))
    write(root/'assets.json',dict(desc=desc,rows=rows,tracks=tracks))
    write(root/'provenance.json',dict(stage=stage.receipt,cast=cast.receipt))
    print('Stored',sum(f.stat().st_size for f in store.iterdir()),len(desc))
if __name__=='__main__': extract()
