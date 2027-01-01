// NODE_PATH must point to the same TypeScript as tools/mods/build.py.
const ts=require('typescript'),fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const [directory,local=path.join(__dirname,'../aither.sword_flight')]=process.argv.slice(2);
function director(root){
    const src=fs.readFileSync(path.join(root,'src/main.ts'),'utf8');
    const js=ts.transpile(src,{target:ts.ScriptTarget.ES2020});
    return new Function(js+'\nreturn director;')();
}
const steer=director(local);
const args={action:'toggle_1',axis:[0,0],pointer:{dx:0,dy:0},buttons:[]};
assert.equal(steer(args).carrier,true);
args.air=[0,100,0];
assert.equal(steer(args).land,true);
args.action='home_2';
assert.equal(steer(args).cancel,true);
args.action='';args.buttons=['forward_1','left_2','up_2'];
const v=steer(args).velocity;
assert(v[0]<0&&v[2]>0&&v[1]>0&&Math.hypot(v[0],v[2])<=215.001);
args.buttons=[];args.axis=[1,0];assert.equal(steer(args).velocity[0],215);
const root=path.join(directory,'projects','beifeng7p.swordflight');
const sample=director(root),data=JSON.parse(fs.readFileSync(path.join(root,'content/route.json')));
let frames=0,cuts=0;
for(let n=1;n<=4;n++)for(let blades=0;blades<=4;blades++)for(const w of [0,1,2,4]){
    const crew=Array.from({length:blades?n:1},(_,i)=>({slot:i,equipment:i===0?'3502':''}));
    const x={from:'Q01',destination:'M15',length:35000,aspect:16/9,crew,rate:100,blades,seats:[w,0,0],
        offsets:data.offsets,state:null,clearance:50,ahead:200};
    let initial=null;
    for(let i=0;i<=100;i++){
        Object.assign(x,{event:i?'sample':'open',elapsed:190*i,progress:i/100,fast:i>70});
        const y=sample(x);
        assert.equal(y.poses.length,crew.length);
        assert.equal(y.carriers.length,Math.min(Math.max(1,blades),n));
        for(const c of y.carriers)assert(c.offset.every(v=>Math.abs(v)<=450)&&c.angles.every(v=>Math.abs(v)<=45));
        assert(y.path[1]<=640&&Math.abs(y.path[0])<=320&&y.speed<=20&&y.speed>=.03);
        assert(!JSON.stringify(y).includes('null'));
        if(i===0)initial=y.carriers;
        if(i===100)assert.deepEqual(initial,y.carriers);
        if(i===50){
            assert(y.flyby&&y.flyby[1]===0);cuts++;
            if(y.carriers.length>1){
                const [a,b]=y.carriers.map(c=>c.offset);
                assert((a[0]-b[0])*(initial[0].offset[0]-initial[1].offset[0])<0);
                assert(Math.abs(a[1]-b[1])>95);
            }
        }
        x.state=y.state;frames++;
    }
    assert.equal(sample({event:'handoff',destination:'M15'}).state.landing,'M15');
    assert.equal(sample({event:'release'}).state,null);
}
console.log({frames,cuts});
