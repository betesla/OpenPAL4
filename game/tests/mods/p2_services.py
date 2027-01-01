"""Signed service contracts for the shared P0 host/device fixture."""
from hashlib import sha256


def add(package):
    def offer(*methods, multi=False, **batches):
        value = dict(version="1.0.0", methods=list(methods), multi=multi)
        if batches:
            value["batches"] = batches
        return value
    fast = offer("scale", multi=True, scale="scaleBatch")
    chain = "probe.chain"
    target = "@service/probe.chain::compute(i32)->i32"
    fingerprint = sha256(("pal4.service.v1:" + target).encode()).hexdigest()

    package("probe.fastjs", dict(entry="src/main.ts", provides={
        "probe.batch": fast, chain: offer("compute", compute="computeBatch"),
        "probe.unbound": offer("denied")}), {"src/main.ts": b"""
function init():number{return 0;}
function scale(n:number):number{return (n*3+7)|0;}
function scaleBatch(data:Int32Array):void{
    for(let i=0;i<data.length;++i)data[i]=data[i]*3+7;
}
function compute(n:number):number{return n*2;}
function computeBatch(data:Int32Array):void{
    for(let i=0;i<data.length;++i)data[i]*=2;
}
function denied(n:number):number{
    return host.services({op:"service.call",caller:"probe.decorate",
                          api:"probe.chain",handler:"compute",value:n}).result;
}
"""})
    requires = dict(interfaces={chain: "^1.0.0"})
    package("probe.fastwasm", dict(wasmSource="src/fast.c", requires=requires, provides={
        "probe.batch": fast, "probe.wasmclient": offer("query")}), {"src/fast.c": rb"""
int init(void){return 0;}
int scale(int n){return (int)((unsigned)n*3u+7u);}
static int slots[4096];
int pal4_batch_buffer(int count){return count>0&&count<=4096 ? (int)slots : 0;}
int scaleBatch(int* data,int count){
    for(int i=0;i<count;++i)data[i]=(int)((unsigned)data[i]*3u+7u);
    return count;
}
int query(int value){
    static const char request[]="{\"op\":\"service.call\",\"api\":\"probe.chain\",\"handler\":\"compute\",\"value\":2}";
    static const char expected[]="\"result\":20";
    char reply[512];
    int n=pal4_services(request,sizeof(request)-1,reply,sizeof(reply));
    for(int i=0;i+(int)sizeof(expected)-1<=n;++i){
        int j=0;
        while(expected[j] && expected[j]==reply[i+j])++j;
        if(!expected[j])return value;
    }
    return -1;
}
"""})
    package("probe.decorate", dict(entry="src/main.ts", requires=requires,
        provides={"probe.client": offer("exercise", "legacy", "vector")},
        hooks=[dict(target=target, fingerprint=fingerprint, phase=phase, handler=name)
               for phase, name in (("before", "pre"), ("around", "wrap"),
                                   ("replace", "substitute"), ("after", "post"))]),
        {"src/main.ts": b"""
function init():number{return 0;}
function pre(n:number):number{return n+1;}
function wrap(n:number):number{return modNext(n)+2;}
function substitute(n:number):number{return n*5;}
function post(n:number):number{return n+3;}
function exercise(n:number):number{
    return host.services({op:"service.call",api:"probe.chain",handler:"compute",value:n}).result;
}
function legacy(n:number):number{return modService("probe.chain","compute",n);}
function vector(n:number):number{
    const response=host.services({op:"service.batch",api:"probe.chain",handler:"compute",values:[n,n+1]});
    return response.mode==="scalar"?response.result[1]:-1;
}
"""})
    return ["probe.fastjs", "probe.fastwasm", "probe.decorate"]
