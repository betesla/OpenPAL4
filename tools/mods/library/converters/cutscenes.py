"""Offline, content-addressed PAL4 movie ports. No downloader, codec, or DLL loader."""
import argparse, contextlib, hashlib, io, json, os, re, struct, sys, zipfile
from pathlib import Path

EDITION={
    "daoanlan.900pvideos":("bik",2608249464,"84843fef2fe01f5e7cbea6f78e3e10bfd603c6560ee729850bec391e4df3ff40"),
    "daoanlan.mp4pilot":("mp4",8777826954,"1fa5437444af5a5b7832840c09297b5e500553f831c4e202f3b0921efb25b1ec")}
KEY="3a2dd8f8bb8fc05978c6e4825b8c0d34dd4d1efa36537b2c0e2063ef1b9f15e712d2fefdc5cb3f30f45bd4a34b59bab5640681e6c9129bb6e5cbccf91e7491bf"
REQUESTS=("1a","end2","pal4a","1l","2l","5m","9k","10l","12f","14o","14s","17d","end1","pal4b")
CHUNK=4<<20

def require(condition,message):
    if not condition:raise ValueError(message)

def load(path):return json.loads(path.read_bytes())
def save(path,doc):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes((json.dumps(doc,ensure_ascii=False,indent=2)+"\n").encode())

def pathkey(path):
    parts=path.replace("\\","/").split("/")
    require(all(p and p not in (".","..") and p==p.rstrip(" .") and ":" not in p and "\0" not in p
                for p in parts),"unsafe member")
    return "/".join(parts)

def fingerprint(path):
    with path.open("rb") as file:return hashlib.file_digest(file,"sha256").hexdigest()

def validate_entry(code,entry):
    _,size,digest=EDITION[code]
    require(entry["sourceKey"]==KEY and entry["size"]==size and entry["sha256"]==digest and
            entry["version"]=="0.1.0" and entry["author"]=="道安澜","release changed; recheck before porting")

def verify(raw,sig):
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec,utils
    require(len(sig)==64,"invalid signature")
    pub=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b"\x04"+bytes.fromhex(KEY))
    value=utils.encode_dss_signature(int.from_bytes(sig[:32],"big"),int.from_bytes(sig[32:],"big"))
    pub.verify(value,raw,ec.ECDSA(hashes.SHA256()))

def catalog(catalog_dir,code,entry):
    validate_entry(code,entry)
    path=catalog_dir/(code+".feed.json")
    raw=path.read_bytes()
    verify(raw,path.with_suffix(".sig").read_bytes())
    require(hashlib.sha256(raw).hexdigest()==entry["feedSha256"],"stale update metadata")
    doc=json.loads(raw)
    require(doc["id"]==code and doc["public_key"]==KEY and
            all(doc[k]==entry[k] for k in ("size","sha256","author","version","name")),"unexpected feed")
    return doc

@contextlib.contextmanager
def opened(source,code,entry):
    """Pin the whole ZIP if present; on installed versions verify all signed files."""
    validate_entry(code,entry)
    with contextlib.ExitStack() as stack:
        if source.is_file():
            require(source.stat().st_size==entry["size"] and fingerprint(source)==entry["sha256"],"wrong ZIP release")
            archive=stack.enter_context(zipfile.ZipFile(source,allowZip64=True))
            files={}
            for info in archive.infolist():
                if info.is_dir():continue
                k=pathkey(info.filename)
                require(k not in files and (info.external_attr>>16)&0o170000!=0o120000,"duplicate/link ZIP entry")
                files[k]=info
            def member(key):
                return archive.open(files[pathkey(key)])
        else:
            if (source/"versions"/entry["version"]).is_dir():source=source/"versions"/entry["version"]
            require(source.is_dir() and not source.is_symlink(),"local signed archive or installed version required")
            def member(key):
                p=source
                for segment in pathkey(key).split("/"):
                    p=p/segment
                    require(not p.is_symlink() and not getattr(p,"is_junction",lambda:False)(),"linked input")
                require(p.is_file() and p.resolve().is_relative_to(source.resolve()),"external member")
                return p.open("rb")
        with member("mod.json") as f:raw=f.read(1<<20)
        with member("mod.sig") as f:sig=f.read(65)
        verify(raw,sig)
        doc=json.loads(raw)
        require(doc["id"]==code and doc["version"]==entry["version"] and doc["author"]==entry["author"] and
                doc.get("public_key",KEY)==KEY,"wrong package identity")
        rows={}
        for row in doc["files"]:
            key=pathkey(row["path"])
            require(key.casefold() not in rows and re.fullmatch("[0-9a-f]{64}",row["sha256"]) and
                    isinstance(row["size"],int) and 0<=row["size"]<=32<<30,"invalid signed file")
            rows[key.casefold()]=dict(row,path=key)
        yield doc,rows,member,hashlib.sha256(raw).hexdigest()

def match(doc,rows,ext,manual=None):
    """Never infer a request by directory order or file length."""
    movies={name for name in rows if name.endswith("."+ext)}
    require(len(movies)==14,"expected fourteen signed movie files")
    def request(name):
        return Path(name.replace("\\","/")).stem.casefold()
    if manual is not None:
        names={request(k):pathkey(v).casefold() for k,v in manual.items()}
        require(len(manual)==14 and set(names)==set(REQUESTS) and set(names.values())==movies,"not a bijection")
        return names
    mapping={}
    def pair(a,b):
        if not isinstance(a,str) or not isinstance(b,str):return
        k=request(a)
        if k not in REQUESTS or not a.casefold().endswith(".bik"):return
        target=b.replace("\\","/").casefold()
        if target not in movies:return
        require(mapping.setdefault(k,target)==target,"ambiguous declared aliases")
    def visit(node):
        if isinstance(node,list):
            for item in node:visit(item)
        elif isinstance(node,dict):
            for k,v in node.items():
                pair(k,v)
                if isinstance(v,(list,dict)):visit(v)
            for a,b in (("source","target"),("from","to"),("request","path"),("original","replacement"),
                        ("game_path","path"),("request","file"),("virtual_path","file"),("target","path"),
                        ("mount","path"),("requested","member"),("request_path","path")):
                pair(node.get(a),node.get(b))
    visit(doc)
    for key in REQUESTS:
        if key in mapping:continue
        same=[name for name in movies if request(name)==key]
        require(len(same)==1,"unresolved movie "+key+"; supply a complete --map from the locally verified package")
        mapping[key]=same[0]
    require(set(mapping.values())==movies,"movie alias collision")
    return mapping

def read_at(stream,offset,n):
    stream.seek(offset)
    data=stream.read(n)
    require(len(data)==n,"short media header")
    return data

def bink(stream,size):
    header=read_at(stream,0,44)
    magic,length,frames,_,_,w,h,num,den,_,tracks=struct.unpack("<4s10I",header)
    require(magic[:3]==b"BIK" and length+8==size and frames and w and h and num and den and tracks,"expected Bink 1 with sound")
    return dict(codec="bink",width=w,height=h,frames=frames,fps=num/den,audioTracks=tracks)

def mp4(stream,size):
    """Bounded ISO BMFF metadata walk, skips mdat without decoding or copying it."""
    budget=4096
    def boxes(start,end):
        nonlocal budget
        pos=start
        while pos<end:
            budget-=1
            require(budget>=0 and end-pos>=8,"bad MP4 box list")
            length,kind=struct.unpack(">I4s",read_at(stream,pos,8))
            head=8
            if length==1:
                head=16;length=struct.unpack(">Q",read_at(stream,pos+8,8))[0]
            if not length:length=end-pos
            require(head<=length<=end-pos,"bad MP4 box size")
            yield kind,(pos+head,pos+length)
            pos+=length
    def find(bounds,name):
        for key,row in boxes(*bounds):
            if key==name:return row
        raise ValueError("missing MP4 box "+repr(name))
    def part(bounds,start,n):
        require(start+n<=bounds[1]-bounds[0],"short MP4 box")
        return read_at(stream,bounds[0]+start,n)
    def u32(bounds,start):
        return int.from_bytes(part(bounds,start,4),"big")
    require(read_at(stream,4,4)==b"ftyp","not ISO BMFF")
    top=(0,size)
    find(top,b"mdat")
    result={}
    for kind,track in boxes(*find(top,b"moov")):
        if kind!=b"trak":continue
        media=find(track,b"mdia")
        typ=part(find(media,b"hdlr"),8,4)
        if typ not in (b"vide",b"soun"):continue
        minf=find(media,b"minf")
        ref=find(find(minf,b"dinf"),b"dref")
        entries=list(boxes(ref[0]+8,ref[1]))
        require(entries and all(key==b"url " and u32(info,0)&1 for key,info in entries),"external media references")
        table=find(minf,b"stbl")
        stsd=find(table,b"stsd")
        codec,body=next(boxes(stsd[0]+8,stsd[1]))
        if typ==b"soun":
            require("audio" not in result,"multiple audio tracks")
            result["audio"]=codec.decode("ascii")
            continue
        require("video" not in result,"multiple video tracks")
        w,h=struct.unpack(">HH",part(body,24,4))
        mdhd=find(media,b"mdhd")
        rate=u32(mdhd,20 if part(mdhd,0,1)==b"\1" else 12)
        stts=find(table,b"stts")
        n=u32(stts,4)
        require(0<n<=1<<18,"excessive time map")
        count=ticks=0
        for number,duration in struct.iter_unpack(">II",part(stts,8,n*8)):
            count+=number;ticks+=duration*number
        require(rate and count and ticks,"bad time base")
        result.update(codec="mp4",video=codec.decode("ascii"),width=w,height=h,frames=count,fps=rate*count/ticks)
    require("video" in result and "audio" in result,"expected sound and video")
    return result

def inspect(stream,size,ext,authored=True):
    meta=(bink if ext=="bik" else mp4)(stream,size)
    if authored and ext=="bik":require((meta["width"],meta["height"]) in ((1200,900),(1600,900)),"not 900p")
    if authored and ext=="mp4":
        require((meta["width"],meta["height"]) in ((4096,3072),(4096,2304)) and
                meta["video"] in ("hvc1","hev1") and meta["audio"]=="mp4a" and
                abs(meta["fps"]-30)<.1,"not a matching 4K HEVC release")
    return meta

class BlockReader:
    """Small random reads across an already staged immutable stream."""
    def __init__(self,store,descriptor):
        self.store=store;self.desc=descriptor
        self.index=-1;self.data=b"";self.pos=0
    def seek(self,pos):
        require(0<=pos<=self.desc["size"],"bad stream offset")
        self.pos=pos
    def read(self,n):
        answer=bytearray()
        width=self.desc["chunkSize"]
        while n and self.pos<self.desc["size"]:
            idx,within=divmod(self.pos,width)
            if self.index!=idx:
                code=self.desc["chunks"][idx]
                require(re.fullmatch("[0-9a-f]{64}",code),"bad block digest")
                path=self.store/code
                require(not path.is_symlink() and path.stat().st_size==min(width,self.desc["size"]-idx*width),"bad block length")
                part=path.read_bytes()
                require(hashlib.sha256(part).hexdigest()==code,"wrong block hash")
                self.index,self.data=idx,part
            part=self.data[within:within+n]
            answer.extend(part);n-=len(part);self.pos+=len(part)
        return bytes(answer)

def transfer(src,size,store=None,expected=None,whole=True):
    total=hashlib.sha256()
    blocks=[]
    left=size
    while left:
        count=min(left,CHUNK)
        data=src.read(count)
        require(len(data)==count,"truncated movie")
        left-=count;total.update(data)
        if store is None:continue
        key=hashlib.sha256(data).hexdigest()
        path=store/key
        if not path.exists():
            stage=store/(key+"."+str(os.getpid())+".part")
            with stage.open("xb") as stream:stream.write(data)
            stage.rename(path)
        require(not path.is_symlink() and path.stat().st_size==count and fingerprint(path)==key,"invalid stream store")
        blocks.append(key)
    require(not whole or not src.read(1),"undeclared bytes")
    digest=total.hexdigest()
    if expected is not None:require(digest==expected,"wrong movie or ancillary member hash")
    return digest,dict(schema=1,size=size,chunkSize=CHUNK,chunks=blocks)

class Project:
    def __init__(self,out,code,manifest):
        self.store=out/"store"
        self.store.mkdir(exist_ok=True,parents=True)
        self.folder=out/"projects"/code
        require(not self.store.is_symlink() and not self.folder.is_symlink() and
                self.folder.resolve().is_relative_to(out.resolve()) and self.store.resolve().is_relative_to(out.resolve()),"external output")
        require(not (self.folder/"mod.json").exists(),"choose a new output folder; project already built")
        self.audit=out/(code+".audit.json")
        self.code=code
        self.records=[]
        self.resources={}
        self.manifest=dict(format=1,id=code,role="extension",hostApi="^1.0.0",resources=self.resources,**manifest)
        self.manifest["requires"]={"capabilities":["vk.movie.source@1","vk.resource.overlay@1"],"packages":{"pal4.base":"^1.0.0"}}
        if code=="daoanlan.900pvideos":
            self.manifest["requires"]["packages"]["pal4plus.graphics"]="^1.3.0"
        if code in EDITION:self.manifest["conflicts"]=[k for k in EDITION if k!=code]
    def add(self,name,src,size,ext,expected=None,whole=True):
        require(name in REQUESTS and name not in [x["request"] for x in self.records],"bad request")
        digest,desc=transfer(src,size,self.store,expected,whole)
        metadata=inspect(BlockReader(self.store,desc),size,ext,self.code in EDITION)
        target="movies/"+self.code+"-"+name+"."+ext
        require(len(target)<=120,"long movie id")
        for key,label,doc in [
                ("media/movie/"+name+".bik","route",dict(format=1,sources=[dict(codec=metadata["codec"],member=target)])),
                ("stream/"+target,"stream",desc)]:
            member="content/"+name+"-"+label+".json"
            save(self.folder/member,doc)
            self.resources[key]=member
        self.records.append(dict(request=name,member=target,sha256=digest,bytes=size,**metadata))
    def finish(self,**info):
        if self.code in EDITION:require(len(self.records)==14,"partial edition")
        save(self.audit,dict(id=self.code,movies=self.records,**info))
        # A partially verified package never has a buildable manifest.
        save(self.folder/"mod.json",self.manifest)

def convert(args):
    code=args.id
    entry=load(args.sources)["entries"][code]
    if args.catalog:catalog(args.catalog,code,entry)
    ext=EDITION[code][0]
    with opened(args.source,code,entry) as (doc,rows,member,signed):
        names=match(doc,rows,ext,load(args.map) if args.map else None)
        project=Project(args.out,code,{k:entry[k] for k in ("name","version","author","description","homepage")})
        for key,row in rows.items():
            if key not in names.values():
                with member(row["path"]) as f:transfer(f,row["size"],expected=row["sha256"])
        for name in REQUESTS:
            row=rows[names[name]]
            with member(row["path"]) as f:project.add(name,f,row["size"],ext,row["sha256"])
            print(name,project.records[-1]["sha256"],flush=True)
        project.finish(author=doc["author"],creator="今天我练出腹肌了吗",signedManifest=signed,
                       archiveHash=entry["sha256"] if args.source.is_file() else None,aliases=names)

def stock(gamedata):
    # The retail VideoA/B containers store Bink streams directly. Only inspect
    # each header and fixed trailer; do not enumerate or export other CPKs.
    names={}
    for label in ("VideoA.cpk","videob.cpk"):
        path=gamedata/label
        if not path.exists():path=gamedata/("videoa.cpk" if label=="VideoA.cpk" else "VideoB.cpk")
        length=path.stat().st_size
        with path.open("rb")as src:
            words=struct.unpack("<10I",read_at(src,0,40))
            require(words[0]==0x1a545352 and words[8] in (3,11),"unsupported original video package")
            pos=words[3]
            for _ in range(words[8]):
                raw=read_at(src,pos,44)
                size=int.from_bytes(raw[4:8],"little")+8
                metadata=bink(io.BytesIO(raw),size)
                tag=read_at(src,pos+size,24).split(b"\0",1)[0].decode("ascii").lower()
                key=tag.removesuffix(".bik")
                require(tag==key+".bik" and key in REQUESTS and key not in names,"not a stock request")
                names[key]=dict(path=path.name,offset=pos,size=size,**metadata)
                pos+=size+58+len(tag)
            require(pos==length,"unknown video CPK tail")
    require(set(names)==set(REQUESTS),"missing original movies")
    return names

def probe(args):
    names=stock(args.gamedata)
    project=Project(args.out,"local.movie_stream_probe",dict(version="1.0.0",name="本机过场块流自测（非高清移植）",author="Local"))
    name=args.request
    entry=names[name]
    with (args.gamedata/entry["path"]).open("rb") as src:
        src.seek(entry["offset"])
        project.add(name,src,entry["size"],"bik",whole=False)
    private={}
    if args.mp4:
        with args.mp4.open("rb") as src:private=inspect(src,args.mp4.stat().st_size,"mp4",False)
    project.finish(stock=names,localMp4Header=private)
    print("Original Bink sample only:",project.records,"other file metadata only:",private)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="task",required=True)
    c=sub.add_parser("convert")
    c.add_argument("--id",choices=EDITION,required=True)
    c.add_argument("--source",required=True,type=Path,help="local ZIP or installed version folder")
    c.add_argument("--out",type=Path,required=True)
    c.add_argument("--sources",type=Path,default=Path(__file__).resolve().parents[1]/"sources.json")
    c.add_argument("--catalog",type=Path)
    c.add_argument("--map",type=Path,help="explicit JSON {stock.bik: signed/member.ext} if legacy alias names differ")
    q=sub.add_parser("probe")
    q.add_argument("--gamedata",type=Path,required=True)
    q.add_argument("--request",choices=REQUESTS,default="1a")
    q.add_argument("--mp4",type=Path,help="optional local MP4 metadata check only")
    q.add_argument("--out",type=Path,required=True)
    args=p.parse_args()
    if args.task=="convert":convert(args)
    else:probe(args)
if __name__=="__main__":main()
