"""Import existing, signed DNC4 rig metadata. No playback, DLL loading or audio access.

Alias order: author's cast.csv SHA256
12824f367ea8ae9aed9090a23b7acd7e21f299c20d9e15d1b991b95177f869f1.
dance_bank.py constructs rig + fit once per model, reused across every track.
Only _0 is needed to recover the per-model topology, chains and contact radii.
"""
import ctypes as c
import hashlib
import json
import math
import struct
try:
    from .compare import local, need
except ImportError:
    from compare import local, need

CAST = """dhs dml dth dzy bac bae bah bai cac cad cae caf cag cbb cbc cbd cbe cbf cbg cbh cbi cbj cca ccb ccc ccd cch cci ccj cda cdb cdc cdd cde cdf cdg cdh cdi cdj ceb cec ced cee cef ceg ceh cei cej cfa cfb cfc cfd cfe cff cfg cfh cfi cfj cga cgb cgc cgd cge cgf cgg cgh cgi cgj cha chb chc chd che chf chg chh chi chj cia cib cic cid cie cif cij cja cjb cjc cjd cje cjf cjg cjh cji cjj daa dac dad dae dag dah dai daj dba dbb dbc dbd dbe dbf dch dci dcj dda ddb ddc ddd ddi dea ded ebj ecj eda edc edd edf edg edh edi eeg efa eff egg ehe ehf ehh eib eic eif eig eih eii eij eja fba fbf fbg fca lad laf lag lai laj lbb lbg lbh lbi lbj lca lcb lcc""".split()

def expand(data, length):
    # Same bounded MSZIP decode as ports/events/dance.py. Windows authoring
    # only; the exported data is plain JSON for both native runtimes.
    dll = c.WinDLL("cabinet.dll", use_last_error=True, winmode=0x800)
    handle, size = c.c_void_p(), c.c_size_t()
    if not dll.CreateDecompressor(2,None,c.byref(handle)):
        raise c.WinError()
    try:
        buf = c.create_string_buffer(length)
        if not dll.Decompress(handle,data,c.c_size_t(len(data)),buf,c.c_size_t(length),c.byref(size)):
            raise c.WinError()
        need(size.value == length, 'Unexpected DNC4 expansion')
        return buf.raw
    finally:
        dll.CloseDecompressor(handle)

def profile(data):
    need(len(data)>=60, 'Short DNC4')
    magic,n,count,active,root,g,*r=struct.unpack_from('<4s5I8f',data)
    need(magic==b'DNC4' and 2<=n<=256 and 3<=count<=7200 and 0<active<=n and root<n and g<=n and
         all(.5<=v<=7 for v in r) and len(data)==60+struct.unpack_from('<I',data,56)[0],'Invalid DNC4')
    raw=expand(data[60:],n*36+g*12+active*4+count*(12+8*active))
    ids=struct.unpack_from('<%di'%n,raw)
    parents=struct.unpack_from('<%di'%n,raw,n*4)
    need(parents[0]==-1 and all(0<=parents[i]<i for i in range(1,n)),'Invalid DNC4 tree')
    chains=list(struct.iter_unpack('<3i',raw[8*n:8*n+12*g]))
    for a,b,t in chains:
        need(0<a<b<n and 0<=t<6 and all(parents[i]==i-1 for i in range(a+1,b+1)), 'Invalid DNC4 chain')
    # Resolve all PAL actor semantics on the author side, never by ID in the renderer.
    def node(i):
        if abs(i) not in ids:return -1
        k=ids.index(abs(i))
        return k if i>0 else parents[k]
    trunk=[max((i for i,x in enumerate(ids) if x in choices),default=-1)
           for choices in [(1045,),(1095,1096)]]
    links=[]
    for side in (0,54):
        links.extend([[node(a),node(b)] for a,b in (
            (1023+side,1002+side),(1002+side,1019+side),
            (1039+side,-(1021+side)),(-(1021+side),1021+side))])
    return dict(ids=ids,parents=parents,chains=chains,trunk=trunk,links=links),r

def install(scene,installed,signed):
    d=scene['interaction']
    need('poseProfiles' not in d and len(set(CAST))==len(CAST)==160,'Duplicate spring bank')
    rigs=[];models={}
    clips=['dance'+str(i) for i in range(5)]
    for i,alias in enumerate(CAST,1):
        need(set(clips)<=set(d['models'][alias]),'Missing animation clips '+alias)
        key=f'gamedata/dancebank/{i}_0.dma'
        row=signed[key]
        need(row['path'].lower()==key and 60<=row['size']<=16<<20,'Invalid spring entry')
        path=local(installed,row['path'])
        need(path.stat().st_size==row['size'],'Invalid spring size')
        data=path.read_bytes()
        need(hashlib.sha256(data).hexdigest()==row['sha256'].lower(),'Unsigned spring bank')
        rig,radius=profile(data)
        if not rig['chains']:continue
        if rig not in rigs:rigs.append(rig)
        models[alias]=dict(rig=rigs.index(rig),radius=radius)
    d['poseProfiles']=dict(clips=clips,rigs=rigs,models=models)
    need(len(json.dumps(scene,ensure_ascii=False,separators=(',',':')).encode())<=262144,'Scene spring budget')
