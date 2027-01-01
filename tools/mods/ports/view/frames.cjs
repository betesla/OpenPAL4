// Run the actual packaged JS of these two local projects, following CLI signature checks.
// Simulates typed frame commands, not the native renderer, camera controller or CSB.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const copy = value => JSON.parse(JSON.stringify(value));
const close = (a,b) => assert.ok(Math.abs(a-b)<1e-6, a+" != "+b);

function load(id) {
    const a = fs.readFileSync(path.join(process.argv[2],"port.beifeng7p."+id+".p4mod"));
    assert.equal(a.toString("ascii",0,8),"P4MOD1\r\n");
    const files = new Map();
    let p=12;
    for(let i=0;i<a.readUInt32LE(8);i++) {
        const n=a.readUInt32LE(p), s=a.readUInt32LE(p+4);
        p+=8;
        files.set(a.toString("utf8",p,p+n),a.toString("utf8",p+n,p+n+s));
        p+=n+s;
    }
    assert.equal(p,a.length-64);
    const manifest=JSON.parse(files.get("mod.json"));
    const names=new Set(manifest.hooks.map(h=>h.handler));
    const unseen=new Set(names);
    let current;
    const context=vm.createContext({
        modSetting:k=>manifest.settings[k].default,
        modInvoke:(_,v,body)=>body(v),
        modFrame:(token,q)=>{
            assert.equal(token,73);
            switch(q.op) {
                case "self": return 5;
                case "get": return copy(current.args[q.index]);
                case "result": return copy(current.result);
                case "read":
                    assert.equal(q.handle,q.field==="flying"?9:5);
                    return copy(current.fields[q.field]);
                case "set": current.args[q.index]=copy(q.value);return;
                case "return": current.result=copy(q.value);return;
                default: assert.fail(q.op);
            }
        }
    });
    vm.runInContext(files.get("dist/main.js"),context);
    assert.equal(context.init(),1);
    const call=(name,args=[],result=null,fields={})=>{
        assert.ok(names.has(name),name);
        unseen.delete(name);
        current={args:copy(args),result:copy(result),fields};
        const value=manifest.hooks.find(h=>h.handler===name).target.includes(".frame(")?73:0;
        assert.equal(context[name](value),value);
        return current;
    };
    call.check=()=>assert.equal(unseen.size,0,[...unseen].join(","));
    return call;
}

function camera() {
    const c=load("first_person");
    const pose={eye:[100,230,-210],target:[100,160,30],forward:[0,0,1],up:[0,1,0],
                right:[1,0,0],angles:[0,0,0],distance:240,requested_distance:240,collision:false};
    const read=(index="0",value=pose)=>c("eye",[index],value).result;
    const lens=()=>c("viewWindow",[16/9],[0.75,0.42]).result;
    c("beginView"); assert.deepEqual(read(),pose); c("endView");
    c("beginFollow"); c("captureFeet",[],[100,10,30]); c("endFollow");
    assert.deepEqual(read(),pose);
    c("beginView");
    assert.deepEqual(read("2"),pose);
    assert.deepEqual(lens(),[0.75,0.42]);
    const cut={...pose,target:[105,160,30]};
    assert.deepEqual(read("0",cut),cut);
    assert.deepEqual(read(),{...pose,eye:[100,160,52]});
    close(lens()[0],1);close(lens()[1],9/16);
    c("endView");assert.deepEqual(lens(),[0.75,0.42]);
    c("forget"); c("beginView"); assert.deepEqual(read(),pose); c("endView");
    c.check();
}

function route(x,y,key) {
    const c=load("swordflight");
    const f=Math.fround, delta=f(.01), d=f(Math.hypot(x,y));
    const velocity=[x,y].map(a=>f(f(a/d)*f(.1)));
    let travel=[0,0];
    const step=v=>f(c("flightStep",[v,delta],f(v*delta)).result);
    const pos=name=>c("glide",[name,[200,120]]).args[1];
    c("resetFlight");
    for (const [yes,threshold_] of [[false,d],[true,0]]) {
        c("accepted",[yes],true,{threshold_});
        c("worldKey",[1]);assert.equal(step(.1),f(.1*delta));
    }
    c("accepted",[true],true,{threshold_:d});
    let peak=120;
    for(let tick=1;tick<=600;tick++) {
        c("travel",[],null,{travel_:travel});
        if(tick===3) c("worldKey",[key]);
        c("mapDraw",[9],null,{flying:true});
        const [left,top]=pos("ImgRole");
        assert.equal(left,200);peak=Math.min(peak,top);
        assert.deepEqual(pos("Other"),[200,120]);
        c("endMapDraw");assert.deepEqual(pos("ImgRole"),[200,120]);
        travel=travel.map((a,i)=>f(a+step(velocity[i])));
        const arrive=f(Math.hypot(...travel))>=d;
        c("finished",[],arrive);
        if(arrive) {
            assert.ok(Math.hypot(travel[0]-x,travel[1]-y)<.0011);
            assert.equal(step(.1),f(.1*delta));
            if(key===1||key===28) assert.equal(tick,3);
            else { assert.ok(tick>3&&tick<500); assert.ok(peak>=40&&peak<41); }
            c.check();
            return {x,y,key,tick,peak};
        }
    }
    assert.fail("route never crossed native arrival threshold");
}
camera();
const routes=[-0.3,0.3].flatMap(x=>[-0.4,0.4].map(y=>route(x,y,0)));
routes.push(route(.3,.4,1),route(-.3,-.4,28));
console.log(JSON.stringify({host:"node-simulated-frames",camera:true,routes}));
