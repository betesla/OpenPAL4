// Only the port's TypeScript runs here. No code is loaded from the original archive.
const vm=require("node:vm"), fs=require("node:fs"), path=require("node:path"), ts=require("typescript");
const assert=require("node:assert/strict");
const source=fs.readFileSync(path.join(process.argv[2],"src/main.ts"),"utf8");
const config=JSON.parse(fs.readFileSync(path.join(process.argv[2],"mod.json"),"utf8")).settings;
const ctx=vm.createContext({modSetting:k=>config[k].default});
vm.runInContext(ts.transpileModule(source,{compilerOptions:{target:ts.ScriptTarget.ES2020}}).outputText,ctx);
const api=vm.runInContext("({init,openFight,step,advance,moves,order,candidates,chain,hit,slots,DATA})",ctx);
const {init,openFight,step,advance,moves,order,candidates,chain,hit,slots,DATA:d}=api;
assert.equal(init(),0);
const plain=obj=>JSON.parse(JSON.stringify(obj,(_,v)=>{
  if (typeof v==="number") assert(Number.isFinite(v),"non-finite service value");
  return v;
}));
function start(inactive=false){
  const roster=[1001,1002,1003,1004,2501,2501].map((role,i)=>({
    id:String(i),role,enemy:i>=4,hp:10000,max:10000,qi:100,mana:1000,mp:1000,name:"角色"+i,
    speed:i>=4?20:60,atk:700,def:100,spirit:500,level:60,magic:[],arts:[],position:[i,0,0]}));
  return {roster,book:{},inactive,escape:true};
}
assert.equal(d.combos.length,11);assert.equal(d.fusions.length,10);assert.equal(d.chain.chains.length,10);
for(const r of d.combos){
  const f=openFight(start()), team=r.actors.map(n=>f.units.find(x=>x.roleName===n));
  const [u]=team,v=f.units[4];
  r.required_elements.forEach((s,i)=>team[i].seat=s);
  if(r.requires_low_hp)u.hp=10;
  const m=moves(f,u).find(x=>x.ref===r.id);
  assert(m,r.id);order(f,u,m,v);
  assert(f.queued.length);assert(team.every(x=>x.combo>0 && x.gauge===0 && x.qi>=0));
  assert(!moves(f,u).some(x=>x.ref===r.id));
  for(let i=0;f.queued.length && i<400;i++)advance(f,80);
  assert(!f.queued.length && v.hp<v.max && d.effects.includes(f.cue.name));plain(f);
}
for(const r of d.fusions){
  const f=openFight(start()),u=f.units[0];
  const casts=f.book[u.roleName].casts;
  assert(!moves(f,u).some(m=>m.ref===r.id));
  r.elements.forEach((e,i)=>casts[e]=r.required_casts[i]);
  const m=moves(f,u).find(x=>x.ref===r.id);
  assert(m,r.id);
  order(f,u,m,candidates(f,u,m)[0]);
  assert.equal(u.mp,u.mana-r.mp_cost);
  for(let i=0;u.cast && i<30;i++) advance(f,80);
  assert(!u.cast && f.info.includes(m.name));plain(f);
}
for(const r of d.chain.chains){
  const f=openFight(start()),v=f.units[4];
  for(let i=0;i<2;i++){
    ++f.actors;chain(f,f.units[i],v,{element:r.elements[i],contact:"harm"},100);
  }
  assert(!f.last && f.info.includes(r.name),r.name);plain(f);
}
{
  const f=openFight(start()),[u,v]=f.units,m={kind:"swap"};
  const first=u.seat,second=v.seat;
  order(f,u,m,{i:slots(f).indexOf(second)});
  assert.equal(v.seat,first);assert.equal(f.book[u.roleName].seat,second);
  const free=slots(f).find(s=>!f.units.some(x=>x.seat===s));
  order(f,u,m,{i:slots(f).indexOf(free)});assert.equal(u.seat,free);
  v.cast={ms:200};hit(f,u,v,50);assert(!v.cast);
  f.focus=0;
  const selected=step({state:f,key:4,dt:0});
  const end=step({state:selected.state,key:5,dt:0});
  assert.equal(end.finish.outcome,3);assert.equal(end.finish.values[4][0],10000);
}
{
  let state=start(true), victory=false;
  for(let i=0;i<5000;i++){
    const reply=plain(step({state,key:-1,dt:80}));
    if(reply.finish){assert.equal(reply.finish.outcome,1);victory=true;break;}
    assert(reply.labels.length && !reply.waiting);
    state=reply.state;
    assert(Buffer.byteLength(JSON.stringify(state))<=49152);
  }
  assert(victory);
}
{
  const state=start();
  state.goods=[[3000,"止血草",1,7200,[9118,2,300,0,0,0]]];
  state.stock={3000:1,3098:1,3096:1};state.cash=999;
  const art=(id,target,money,cost=[])=>({id,target,money,cost,name:"术"+id,qi:10,clip:"T01"});
  state.classic={5513:art(5513,3,0,[[3098,1],[3096,1]]),5510:art(5510,4,1000)};
  state.roster[2].arts=[5513];state.roster[1].arts=[5510];
  const f=openFight(state),[u,b,c]=f.units;
  const item=moves(f,u).find(x=>x.kind==="item");
  assert.equal(candidates(f,u,item).length,0);
  u.hp=100;f.focus=0;
  step({state:f,key:3,dt:0});
  step({state:f,key:1,dt:0});
  const used=step({state:f,key:5,dt:0});
  assert.equal(u.hp,400);assert.equal(f.stock[3000],0);
  assert.deepEqual(plain(used.charge),[3000,-1]);assert.equal(used.motion[0][0],0);
  assert(!moves(f,b).some(x=>x.id===5510));
  const dose=moves(f,c).find(x=>x.id===5513);
  order(f,c,dose,u);assert.equal(u.hp,4400);assert.equal(f.stock[3096],0);
  assert(!moves(f,c).some(x=>x.id===5513));assert.equal(f.charge[0],5513);
  f.cash=1000;const toss=moves(f,b).find(x=>x.id===5510), foe=f.units[4];
  order(f,b,toss,foe);assert.equal(f.cash,0);assert.equal(foe.hp,foe.max-2000);
  plain(f);
}
{
  const input=start(),target=input.roster[4];
  target.ai=25;target.qi=15;
  target.actions=[{name:"毒雨",id:15001,target:2,skill:17057,qi:10,mp:0,type:1,clip:"X01"}];
  input.patterns={25:{config:[.25,.25,.6,.5,.25,.25,.6,.3,.25,.25,.6,30,0],
                         rates:{23:[.2,.2,.5,.1,0,0,0,0,0,0,0,0,1]}}};
  input.seed=987;
  const f=openFight(input), enemy=f.units[4];
  enemy.gauge=64;
  const frame=step({state:f,key:-1,dt:80});
  assert(frame.notice.includes("毒雨"));assert.equal(enemy.qi,5);
  assert.equal(frame.motion[0][2][0],"X01");
  assert(f.units.some(x=>x.status.poison));plain(f);
}
{
  const f=openFight(start()), [u,b]=f.units, foe=f.units[4];
  assert.equal(foe.max,13500);
  const control=JSON.parse(fs.readFileSync(path.join(process.argv[2],"content/director.json"),"utf8"));
  assert.equal(control.bindings.H,8);assert.equal(control.bindings.Shift,9);
  assert.equal(control.affinity,true);
  assert.equal(control.bindings["Pad.lt+rt"],27);assert.equal(control.bindings["Pad.rt+leftstick"],28);
  assert.equal(foe.speed,20);
  f.focus=0;
  const key=n=>step({state:f,dt:0,key:n});
  assert(key(8).state.options.active);assert(!key(8).state.options.active);
  assert(key(9).labels.some(row=>row[0].includes("1.35")));
  const buttons=key(14).labels.filter(row=>row[5]>=0);
  assert(buttons.some(r=>r[5]===6));
  for(const [i,[_t,x,y,w,h]] of buttons.entries()){
    assert(x>=0 && y>=0 && x+w<=800 && y+h<=600);
    assert(!buttons.slice(i+1).some(([,l,t,a,b])=>x<l+a && l<x+w && y<t+b && t<y+h));
  }
  key(16);assert.equal(f.options.speed,11);
  key(23);assert(u.noSeat);key(14);key(7);assert.notEqual(f.special,"swap");
  key(23);assert(!u.noSeat);
  key(22);assert(!moves(f,u).some(x=>x.kind==="combo"));key(22);
  for(const e of slots(f))f.book[u.roleName].casts[e]=100;
  key(24);assert(!moves(f,u).some(x=>x.kind==="fusion"));key(24);
  const frame=key(13);assert(frame.labels.some(r=>r[1]===24 && r[2]===552));
  key(21);assert(!key(13).labels.some(r=>r[2]===552));
  const spell=Object.values(d.spells).find(x=>x.target===2 && x.contact==="harm");
  assert(spell);
  b.cast={move:spell,target:foe.i,ms:90};
  const life=foe.hp;
  assert(!key(9).waiting);
  advance(f,100);
  assert(foe.hp<life && !b.cast && f.focus===0 && foe.gauge===0);
  assert.equal(f.damage,life-foe.hp);assert.equal(f.hits,1);
  f.focus=-1;assert(f.presentation>0);advance(f,60);assert(foe.gauge>0);
  const before=foe.gauge;f.options.speed*=2;advance(f,60);
  assert(Math.abs(foe.gauge-before*3)<1e-6);
  plain(f);
}
{
  const f=openFight(start());f.focus=0;
  const u=f.units[0];for(const e of slots(f))f.book[u.roleName].casts[e]=100;
  const first=moves(f,u).find(x=>x.kind==="fusion");
  const frame=step({state:f,key:28,dt:0});
  assert(u.cast && u.cast.move.ref===first.ref && frame.notice.includes(first.name));
  assert.equal(u.mp,u.mana-first.mp);
}
{
  const prev=ctx.modSetting;
  ctx.modSetting=k=>k==="use_file_balance"?false:k==="enemy_hp_scale"?5:prev(k);
  init();const f=openFight(start());assert.equal(f.units[4].max,5000);
  ctx.modSetting=prev;init();
  const u=f.units[0];u.cd=1;u.gauge=64;
  advance(f,20);assert.equal(u.cd,1);
  const spell=Object.values(d.spells).find(x=>x.target===2 && x.contact==="harm");
  order(f,u,spell,f.units[4]);assert(u.cast.move.noChain);assert.equal(u.cd,0);
}
{
  for(const zero of [false,true]){
    const f=openFight(start()); f.focus=0; f.units[3].seat="thunder";
    const cmd=(key,dt=0)=>plain(step({state:f,key,dt}));
    cmd(14);
    const buttons=cmd(29).labels.map(r=>r[5]);
    for(let id=30;id<=38;id++)assert(buttons.includes(id),"missing control "+id);
    cmd(30);cmd(33);
    if(zero){for(let i=0;i<16;i++)cmd(38);cmd(31);cmd(34);}
    cmd(14);cmd(12);
    const fire=cmd(5);
    assert.deepEqual(fire.camera,zero?[1100,-40,16,35]:[1100,-20,8,18]);
    assert.equal(f.queued[0].asset,"HBCut");
    const sounds=frame=>(frame.cues||[]).filter(c=>c.name==="HBWE076").length;
    for(let i=0;i<4;i++)assert.equal(sounds(cmd(-1,200)),0);
    assert.equal(sounds(cmd(-1,50)),zero?0:1);
    const hit=cmd(-1,150);
    assert.equal(hit.cue.name,"HBCut");
    assert.deepEqual(hit.cue.style,[zero?100:85,55]);
    assert.deepEqual(hit.camera,zero?[420,-40,16,35]:[420,-20,8,18]);
    assert.equal(sounds(hit),zero?1:0);
    assert.equal(sounds(cmd(-1,20)),0);
    cmd(14);cmd(29);
    assert.deepEqual(cmd(30).camera,[0,0,0,0]);
  }
  for(const on of [false,true]){
    const f=openFight(start());f.units[3].seat="thunder";f.options.echo=on;
    const u=f.units[1];
    const m=moves(f,u).find(x=>x.ref==="combo_lingsha_ziying");
    assert(m);order(f,u,m,f.units[4]);
    assert(!f.camera);
    assert.deepEqual(plain((f.cues||[]).filter(c=>c.name==="N4ShadowBlade").map(c=>c.target)),on?[1,3]:[]);
  }
}
{
  const previous=ctx.modSetting;
  const startWith=settings=>{
    ctx.modSetting=k=>Object.hasOwn(settings,k)?settings[k]:previous(k);
    init();
    const f=openFight(start());
    advance(f,100);return f;
  };
  const base=startWith({}),off=startWith({use_file_balance:false});
  const custom=startWith({enemy_speed_scale:8,enemy_hp_scale:15,atb_speed_scale:20});
  const near=(x,y)=>assert(Math.abs(x-y)<1e-8);
  near(base.units[4].gauge,off.units[4].gauge*1.2);
  near(custom.units[4].gauge,off.units[4].gauge*1.6);
  assert.equal(off.units[4].max,10000);assert.equal(custom.units[4].max,15000);
  const v=base.units[4],u=base.units[0];
  base.focus=0;
  const before=v.gauge;
  advance(base,100);near(v.gauge,before);
  step({state:base,key:8,dt:0});advance(base,100);near(v.gauge,before*1.65);
  const price=()=>moves(base,u).find(x=>x.id===5006).mp;
  u.magic=[5006];u.seat="fire";
  assert.equal(price(),Math.ceil(d.spells[5006].mp*.85));
  step({state:base,key:23,dt:0});assert.equal(price(),d.spells[5006].mp);
  step({state:base,key:24,dt:0});
  const book=base.book[u.roleName],count=book.casts.fire;
  cast(base,u,5006,v);
  assert.equal(book.casts.fire,count);assert(!base.last);
  v.gauge=50;v.cast={ms:100};hit(base,u,v,1);
  near(v.gauge,50-64*.22);assert(!v.cast);
  ctx.modSetting=previous;init();
}
function cast(f,u,id,v){
  if(!u.magic.includes(id))u.magic.push(id);
  const m=moves(f,u).find(x=>x.id===id);
  assert(m,"unavailable spell "+id);assert(candidates(f,u,m).includes(v));
  const before=u.mp;
  order(f,u,m,v);
  assert.equal(u.mp,before-m.mp);
  advance(f,u.cast.ms);assert(!u.cast);
  plain(f);
}
for(const r of d.chain.chains.filter(x=>x.effect==="damage" || x.effect==="splash")){
  for(const boss of [false,true]){
    const f=openFight(start()),v=f.units[4],x=r.effect==="splash"?f.units[5]:v;
    x.hp=x.max=1003;x.boss=boss;
    r.elements.forEach((element,i)=>{++f.actors;chain(f,f.units[i],v,{element,contact:"harm"},5000);});
    const loss=x.max-x.hp;
    assert(Number.isInteger(loss));
    if(boss)assert.equal(loss,50,r.name);else assert(loss>50,r.name);
  }
}
{
  const f=openFight(start()),[u,b]=f.units,foe=f.units[4];
  u.hp=1;
  const can=()=>moves(f,u).some(x=>x.ref==="combo_four");
  assert(can());
  for(const k of ["sleep","bound","silence"]){
    b.status[k]={turns:2};assert(!can(),k);delete b.status[k];
  }
  b.status.seal={turns:2};assert(can());
  b.hp=0;assert(!can());
  cast(f,u,5002,b);assert.equal(b.hp,2000);
  b.hp=1;cast(f,u,5001,b);assert.equal(b.hp,5001);
  b.hp=1;cast(f,u,5005,u);assert.equal(b.hp,8001);
  b.hp=1;b.status.poison={turns:2,rate:1};
  cast(f,u,5022,u);assert.equal(b.hp,5001);assert(b.status.poison);
  cast(f,u,5026,b);assert.equal(b.hp,b.max);
  for(const [id,key,rate,turns] of [[5013,"attack",20,9],[5019,"speed",20,5],[5025,"defense",20,9],[5007,"fire",35,9]]){
    cast(f,u,id,b);assert.deepEqual(plain(b.status[key]),{turns,rate});
  }
  assert.equal(b.status.attack.rate,20);
  foe.cast={ms:9990,move:{},target:0};foe.qi=0;
  for(const id of [5009,5015]){
    cast(f,u,id,foe);assert.equal(foe.hp,foe.max);assert(foe.cast);
    assert.equal(foe.qi,0);assert.equal(f.hits,0);
  }
  assert.equal(foe.status.defense.turns,3);assert.equal(foe.status.resist.rate,-.25);
  u.noSeat=true;
  cast(f,u,5017,foe);assert(!foe.cast);
  assert.equal(foe.max-foe.hp,684);assert.equal(foe.status.bound.turns,1);
}
// Real 1.2.4 Monster slots: 红纸马 -> 业火 / 如意婆婆 -> 云之幻境.
for(const [role,id,skill,school,seat,counter] of [[2518,13004,7630,1,"fire","thunder"],[2527,13007,7629,0,"water","fire"]]){
  const src=start();src.roster[4].role=role;
  const f=openFight(src),caster=f.units[4],v=f.units[0];
  caster.spirit=500;
  const strike=()=>{
    const hp=v.hp;
    order(f,caster,{name:"测试",kind:"enemy",magic:true,id,skill,scale:1,target:2,mp:30,qi:0,school},v);
    advance(f,caster.cast.ms);return hp-v.hp;
  };
  v.seat=seat;assert.equal(strike(),1360);
  v.seat=counter;assert.equal(strike(),1920);
  step({state:f,key:23,dt:0});assert.equal(strike(),1600);
  cast(f,v,5003,v);assert.equal(v.status.absorb.turns,5);assert.equal(strike(),-1600);
  cast(f,v,5016,v);assert(!v.status.absorb);assert.equal(strike(),0);
  cast(f,v,5028,v);assert(!v.status.screen);assert.equal(v.status.wall.turns,5);assert.equal(strike(),1600);
  assert.equal(hit(f,caster,v,90),0);
}
for(const [id,scale] of [[13047,.6],[13048,1.5],[13049,.9],[13050,.7],[13051,1]]){
  const f=openFight(start()),u=f.units[0];
  u.noSeat=true;
  for(const x of f.units.slice(4))x.affinity={elements:[0,0,0,0,0],extract:[0,0,0,0,0,0]};
  cast(f,u,id,f.units[4]);assert.equal(u.mp,100);
  for(const x of f.units.slice(4))assert.equal(x.max-x.hp,800*scale);
  assert(!moves(f,u).some(m=>m.id===id));
}
for(let i=0;i<4;i++){
  const f=openFight(start()),u=f.units[i],v=f.units[4];u.noSeat=true;
  const pick=id=>moves(f,u).find(x=>x.id===id);
  const ultimate=15103+i;
  u.level=52;assert(!pick(ultimate));u.level=53;
  if(i===3){
    f.classic[5520]={id:5520,name:"四方肃敛",target:0,need:0,qi:0,money:0,cost:[]};u.arts=[5520];
    assert(!pick(ultimate));
    order(f,u,pick(5522),u);assert(!u.status.defense && u.swords);assert(pick(ultimate));
    order(f,u,pick(5520),u);assert(!u.swords && u.status.block);assert(!pick(ultimate));
    order(f,u,pick(5522),u);assert(u.swords && !u.status.block);assert.equal(u.qi,80);
  }
  order(f,u,pick(ultimate),v);assert.equal(u.qi,i===3?0:10);assert(!u.swords);
  for(const x of f.units.slice(4))assert.equal(x.max-x.hp,1800);
}
{
  assert.equal(Object.keys(d.combat.monsters).length,126);
  assert.equal(Object.keys(d.combat.spellScale).length,19);
  if(process.argv[3])assert.deepEqual(plain(d.combat.spellScale),JSON.parse(fs.readFileSync(process.argv[3],"utf8")).spellScale);
  const f=openFight(start()),u=f.units[0],x=f.units[4];u.noSeat=true;
  x.hp=5000;
  for(const [role,loss] of [[2501,432],[2518,1440],[2527,0],[2530,-720]]){
    x.role=role;
    const before=x.hp;
    cast(f,u,5000,x);assert.equal(before-x.hp,loss,"water vs "+role);
  }
  x.role=2537;
  const normal=moves(f,u)[0],hp=u.hp;
  order(f,u,normal,x);assert.equal(hp-u.hp,1200);
  // Effective data from equipment and an overlapping mod override base data.
  u.affinity={damage:[.5,1.5],additional:[100,0,0,0,0,0]};
  x.affinity={react:[0,0,0,0,0,0],extract:[.5,0,0,0,0,0]};
  let before=x.hp;
  order(f,u,normal,x);assert.equal(before-x.hp,1000);assert.equal(hp-u.hp,1200);
  before=x.hp;cast(f,u,5000,x);assert.equal(before-x.hp,720);
  x.affinity.react[1]=.25;before=u.hp;cast(f,u,5000,x);assert.equal(before-u.hp,180);
  plain(f);
}
console.log("timeline TS: signed monster affinity and effective frame overrides, boss caps, locked helpers, statuses, elemental attacks, seven-tier spells and four ultimates passed");
console.log("timeline TS: camera, lead, echoes, quality, softness, and cancellation passed");
console.log("timeline TS: combinations, fusions, chains, positions, interrupt, escape, auto, bag, two-stage prices, AI and motions passed");
