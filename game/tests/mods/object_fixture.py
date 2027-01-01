"""Append before packaging. The normal fixture compiler signs both providers."""


def add_objects(manifest, files, wasm, wasm_files):
    for target, api, method in ((manifest, "probe.objects", "registryTest"),
                                (wasm, "probe.borrower", "borrowTest")):
        target.setdefault("provides", {})[api] = dict(version="1.0.0", multi=False, methods=[method])
    files["src/main.ts"] += b"""
function registryTest(n:number):number {
    const call = host.objects;
    const to = "probe.second";
    const id = "probe.first:keep";
    if(n===0){
        call({op:"factory",factory:"actor",defaults:{hp:10}});
        call({op:"factory",factory:"short",lifetime:"generation",defaults:{}});
        call({op:"create",factory:"short",id:"scratch"});
        const keep=call({op:"create",factory:"actor",id:"keep"});
        const temp=call({op:"create",factory:"actor",id:"gift"});
        if(!call({op:"release",handle:temp}).ok)return -10;
        const gift=call({op:"create",factory:"actor",id:"gift"});
        if(call({op:"release",handle:temp}).error!=="object.stale")return -11;
        call({op:"write",handle:keep,component:"hp",value:72});
        call({op:"write",handle:keep,component:"saved",value:keep});
        if(call({op:"read",handle:gift,component:"hp"}).value!==10)return -12;
        call({op:"lend",handle:gift,to});
        return call({op:"list"}).length;
    }
    const handle=call({op:"lookup",id});
    if(n===1){
        const gift=call({op:"lookup",id:"probe.first:gift"});
        const revised=call({op:"revoke",handle:gift,to});
        if(call({op:"describe",handle:gift}).error!=="object.stale")return -13;
        return call({op:"offer",handle:revised,to}).nonce?1:0;
    }
    if(n===2)return call({op:"lookup",id:"probe.first:gift"}).error==="object.missing"?2:0;
    const old=call({op:"read",handle,component:"saved"}).value;
    if(call({op:"read",handle:old,component:"hp"}).error!=="object.stale")return -14;
    const hp=call({op:"read",handle,component:"hp"}).value;
    if(n===4){
        call({op:"remove",handle,component:"saved"});
        call({op:"release",handle});
        call({op:"unregister",factory:"actor"});
    }
    return hp;
}
"""
    wasm_files["src/contract.c"] += br"""
int borrowTest(int n){
    char handle[192], req[384], result[192];
    const char *lookup="{\"op\":\"lookup\",\"id\":\"probe.first:gift\"}";
    int len=0;
    while(lookup[len])++len;
    int count=pal4_objects(lookup,len,handle,sizeof(handle));
    if(count<=0 || count>=sizeof(handle))return -1;
    const char *head=n==0?"{\"op\":\"read\",\"component\":\"hp\",\"handle\":":
                     n==1?"{\"op\":\"release\",\"handle\":":
                     n==2?"{\"op\":\"accept\",\"handle\":":
                          "{\"op\":\"describe\",\"handle\":";
    len=0;
    while(head[len]){req[len]=head[len];++len;}
    for(int i=0;i<count;++i)req[len++]=handle[i];
    req[len++]='}';
    int size=pal4_objects(req,len,result,sizeof(result));
    if(size<=0 || size>=sizeof(result))return -2;
    const char *needle=n==0?"\"value\":10":n==1?"object.denied":
                       n==2?"\"nonce\":":"\"owner\":\"probe.second\"";
    for(int i=0;i<size;++i){
        int j=0;
        while(i+j<size && needle[j] && result[i+j]==needle[j])++j;
        if(!needle[j])return 100+n;
    }
    return -3;
}
"""
