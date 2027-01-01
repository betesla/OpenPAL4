"""Opaque tokens in signed TS and Wasm probes. No native addresses in a package."""
import json


def add_compound(surface, manifest, files):
    rows=json.loads(surface.read_bytes())["functions"]
    for method,name in (("Find","member"),("ListEntries","entries")):
        row,=[r for r in rows if r["signature"].startswith("pal4::portable::PackageReader::"+method+"(")]
        frame=row["frame"]
        assert frame["replace"]
        manifest["hooks"].append(dict(target=frame["target"],phase="around",handler=name,
                                      fingerprint=frame["fingerprint"]))
    files["src/main.ts"]+=b"""
function member(t:number):number {
    if(modFrame<string>(t,{op:"get",index:0})==="virtual/p2")
        modFrame(t,{op:"return",value:{offset:27,packed_bytes:5,decoded_bytes:8,encryption:0,codec:1}});
    else modFrame(t,{op:"next"});
    return t;
}
function entries(t:number):number {
    modFrame(t,{op:"return",value:[{name:"virtual/p2",hash:52,parent_hash:1,directory:false}]});
    return t;
}
"""


def add_frames(surface, manifest, files, wasm, wasm_files):
    rows=json.loads(surface.read_bytes())["functions"]
    def use(package,method,phase,handler):
        row,=[r for r in rows if r["signature"].startswith("pal4::portable::"+method+"(")]
        frame=row["frame"]
        assert phase in frame["phases"]
        package["hooks"].append(dict(target=frame["target"],phase=phase,handler=handler,
                                     fingerprint=frame["fingerprint"]))

    use(manifest,"PackageMemberStream::Seek","around","aroundSeek")
    use(manifest,"PackageMemberStream::Position","after","readPosition")
    use(manifest,"PackageMemberStream::PackageMemberStream","after","created")
    use(manifest,"PackageReader::ReadRaw","replace","replaceRaw")
    use(manifest,"PackageReader::Read","around","aroundRead")
    use(wasm,"PackageMemberStream::Seek","before","prepareSeek")
    files["src/main.ts"]+=b"""
let expired = 0;
function created(t:number):number {
    const me=modFrame<number>(t,{op:"self"});
    if(modFrame<string>(t,{op:"read",handle:me,field:"position_"})!=="0")throw Error("ctor");
    expired=me;
    return t;
}
function aroundSeek(t:number):number {
    const me=modFrame<number>(t,{op:"self"});
    const x=modFrame<string>(t,{op:"get",index:0});
    if(x==="91338"){
        if(!expired || me===expired)throw Error("handle reuse");
        modFrame(t,{op:"set",index:0,value:"91339"});
        modFrame(t,{op:"next"});
        if(modFrame<string>(t,{op:"call",handle:me,method:"Position",args:[]})!=="91339")throw Error("method");
        modFrame(t,{op:"write",handle:me,field:"position_",value:"91340"});
    }else if(x==="91344"){
        modFrame(t,{op:"write",handle:me,field:"position_",value:"99999"});
        modFrame(t,{op:"read",handle:expired,field:"size_"});
    }else modFrame(t,{op:"next"});
    return t;
}
function readPosition(t:number):number {
    if(modFrame<string>(t,{op:"result"})==="91340")modFrame(t,{op:"return",value:"91341"});
    return t;
}
function replaceRaw(t:number):number {
    const path=modFrame<string>(t,{op:"get",index:0});
    if(path==="probe/raw" && modFrame<string>(t,{op:"get",index:1})==="9007199254740993"){
        modFrame(t,{op:"return",value:"3"});
    }else modFrame(t,{op:"original"});
    return t;
}
function aroundRead(t:number):number {
    if(modFrame<string>(t,{op:"get",index:0})==="probe/bytes")
        modFrame(t,{op:"return",value:[10,255,3]});
    else modFrame(t,{op:"next"});
    return t;
}
"""
    wasm_files["src/contract.c"]+=br"""
int prepareSeek(int t){
    const char get[]="{\"op\":\"get\",\"index\":0}";
    char out[32];
    int n=pal4_frame(t,get,sizeof(get)-1,out,sizeof(out));
    if(n==7 && out[1]=='9' && out[2]=='1' && out[3]=='3' && out[4]=='3' && out[5]=='7'){
        const char set[]="{\"op\":\"set\",\"index\":0,\"value\":\"91338\"}";
        if(pal4_frame(t,set,sizeof(set)-1,out,sizeof(out))!=4)return -1;
    }
    return t;
}
"""
