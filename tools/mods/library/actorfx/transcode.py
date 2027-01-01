"""Transcode signed author CP3 pages from Windows MSZIP to portable zlib.
The pose keys, bind stream and delta bytes remain bit-identical. No DLL is loaded.
"""
import argparse,ctypes as C,hashlib,json,struct,zlib,zipfile
from pathlib import Path
DIGEST='7f9440496e0a37c76c6556d8c99f7391235200badc919ceb16b768cac1d0c374'
SOURCE='gamedata/cloth/beifeng7p.lm107_pearsnow/'

def exact(f,n):
 b=f.read(n)
 if len(b)!=n:raise ValueError('Truncated cache')
 return b

def transcode(archive,out):
 with archive.open('rb') as f:
  if hashlib.file_digest(f,'sha256').hexdigest()!=DIGEST:raise ValueError('Unrecognized author release')
 if out.exists():raise FileExistsError('Output exists')
 out.mkdir(parents=True)
 cab=C.WinDLL('cabinet',use_last_error=True);h=C.c_void_p()
 cab.CreateDecompressor.argtypes=[C.c_int,C.c_void_p,C.POINTER(C.c_void_p)];cab.CreateDecompressor.restype=C.c_int
 cab.Decompress.argtypes=[C.c_void_p,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)];cab.Decompress.restype=C.c_int
 cab.CloseDecompressor.argtypes=[C.c_void_p]
 if not cab.CreateDecompressor(2,None,C.byref(h)):raise C.WinError(C.get_last_error())
 try:
  with zipfile.ZipFile(archive) as z:
   spec=json.loads(z.read(SOURCE+'outfit.json'));(out/'outfit.json').write_text(json.dumps(spec,indent=2)+'\n',encoding='utf8')
   with z.open(SOURCE+'poses.cp3') as src,(out/'poses.cpvk').open('wb') as dst:
    magic,frames,features,vertices=struct.unpack('<8sIII',exact(src,20))
    if magic!=b'CPFIT3Z1' or frames!=sum(x['frames'] for x in spec['clips']) or features!=len(spec['features']) or vertices!=sum(x['vertices'] for x in spec['batches']):raise ValueError('Invalid cache structure')
    dst.write(struct.pack('<8sIII',b'CPVK0001',frames,features,vertices))
    size=frames*features*48+vertices*64
    while size:
     b=exact(src,min(size,4<<20));dst.write(b);size-=len(b)
    pages=0
    for clip in spec['clips']:
     for start in range(0,clip['frames'],12):
      n=min(12,clip['frames']-start); width=4 if clip['storage']=='f32' else 2
      if clip['storage'] not in ('q10','f32'):raise ValueError('Unsupported clip encoding')
      compressed=struct.unpack('<I',exact(src,4))[0];limit=n*vertices*3*width
      if not compressed or compressed>limit*2+65536 or limit>128<<20:raise ValueError('Unsafe page')
      buf=exact(src,compressed);output=C.create_string_buffer(limit);got=C.c_size_t()
      if not cab.Decompress(h,buf,len(buf),output,limit,C.byref(got)) or got.value!=limit:raise ValueError('MSZIP page corrupt')
      raw=output.raw;encoded=zlib.compress(raw,1)
      if zlib.decompress(encoded)!=raw:raise ValueError('Portable page mismatch')
      dst.write(struct.pack('<I',len(encoded)));dst.write(encoded);pages+=1
    if src.read(1):raise ValueError('Trailing cache data')
  return {'clips':len(spec['clips']),'frames':frames,'features':features,'vertices':vertices,'pages':pages,'originalSha256':DIGEST,'convertedSha256':hashlib.file_digest((out/'poses.cpvk').open('rb'),'sha256').hexdigest()}
 finally:cab.CloseDecompressor(h)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--archive',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
 report=transcode(a.archive,a.out);(a.out/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf8');print(json.dumps(report))
