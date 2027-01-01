// Signed tables are appended as DATA by restore.py. No host pointers or ambient save paths.
type Row = any;
const elements = ["water","fire","thunder","wind","earth"];
const roles = ["tianhe","lingsha","mengli","ziying"];
const counters: Row = {water:"fire",fire:"thunder",thunder:"wind",wind:"earth",earth:"water"};
let defaults: Row;
function init(): number {
    defaults={
        active:modSetting("active"), autoplay:modSetting("autoplay"),
        seats:modSetting("enable_wuling_formation"), combo:modSetting("enable_combo_aid"),
        dual:modSetting("enable_dual_magic"), file:modSetting("use_file_balance"),
        numbers:modSetting("combat_numbers"), help:modSetting("skill_help"),
        speed:modSetting("atb_speed_scale"), enemy:modSetting("enemy_speed_scale"),
        hp:modSetting("enemy_hp_scale"),
        camera:modSetting("skill_camera"), light:modSetting("light_camera"),
        soften:modSetting("soften_flash"), echo:modSetting("image_echo"),
        quality:modSetting("quality"), lead:modSetting("sound_lead_ms"), shake:modSetting("camera_shake")
    };
    return 0;
}
function scale(f:Row,kind:"speed"|"hp"):number {
    const s=f.options;
    const n=kind==="hp"?s.hp:s.enemy;
    return n===10 && s.file?DATA.balance["default_enemy_"+kind+"_scale"]:n/10;
}
function cap(v:number, max:number) {return Math.max(0, Math.min(max, Math.round(v)));}
function openFight(input:Row):Row {
    const f:Row={units:input.roster,book:input.book,escape:input.escape,auto:false,
        now:0,actors:0,turns:0,focus:-1,pick:0,target:0,info:"行动槽蓄满后下令",last:null,queued:[],cancel:false};
    Object.assign(f,{seed:input.seed??1,goods:input.goods||[],stock:input.stock||{},cash:input.cash||0,
        classic:input.classic||{},patterns:input.patterns||{},presentation:0});
    f.options={...defaults};
    f.demo=!!input.inactive;
    f.auto=f.demo || f.options.autoplay;
    f.hpScale=scale(f,"hp");
    const free=new Set<string>(DATA.forms.slots.map((x:Row)=>x.element));
    for(const [i,u] of f.units.entries()){
        u.i=i;u.bouts=0;u.gauge=0;u.guard=false;u.cd=0;u.status={};u.combo=0;u.ready=false;
        if(u.enemy){
            u.nativeMax=u.max;
            u.max=cap(u.max*f.hpScale,2000000000);
            u.hp=cap(u.hp*f.hpScale,u.max);
            // Scale the gauge once, not the native speed used by other rules.
            continue;
        }
        u.roleName=roles[u.role-1001]||u.id;
        u.noSeat=!f.options.seats;
        if(!roles.includes(u.roleName))continue;
        const book=f.book[u.roleName]||(f.book[u.roleName]={casts:{},seat:""});
        if(![...free].includes(book.seat))book.seat="";
        if(book.seat) free.delete(book.seat);
        u.seat=book.seat;
        if(f.options.dual)train(u,book);
    }
    for(const u of f.units)if(!u.enemy && !u.seat && roles.includes(u.roleName)){
        const preferred=["fire","wind","water","earth"][u.role-1001];
        u.seat=free.has(preferred)?preferred:[...free][0];
        free.delete(u.seat);f.book[u.roleName].seat=u.seat;
    }
    return f;
}
function train(u:Row,book:Row) {
        for(const e of elements){
            const count=u.magic.filter((k:number)=>DATA.spells[k]?.element===e && k<13047).length;
            book.casts[e]=Math.max(cap(book.casts[e]||0,999999),count*DATA.proficiency.points_per_learned_spell);
        }
}
function stat(u:Row,k:string){
    const cell=u.noSeat?undefined:DATA.bonuses.slots[u.seat];
    const bonus=cell?.roles?.[u.roleName]?.[k]??cell?.base[k]??0;
    const key=({defense:"def",attack:"atk"} as Row)[k]||k;
    return Math.max(1, Math.round(u[key]*(100+bonus+(u.status[k]?.rate||0))/100));
}
function living(f:Row,enemy:boolean):Row[]{return f.units.filter((a:Row)=>a.enemy===enemy && a.hp>0);}
function hit(f:Row,u:Row,v:Row,power:number,push=0,limit=1,magic=false,secondary=0){
    if(!v.hp)return 0;
    if(u!==v && !magic && v.status.block && chance(f)<v.status.block.rate*.01)return 0;
    if(u!==v && (magic?v.status.screen:v.status.wall))return 0;
    // A percentage ceiling is an upper bound on *integral* HP, even for
    // a low-HP boss. A zero-damage bonus must not cancel a cast.
    const ceiling=v.boss?Math.floor(v.max*limit):v.max;
    if(ceiling<=0)return 0;
    const loss=Math.max(1,cap(power*(v.guard?.5:1),ceiling));
    const amount=Math.min(v.hp,loss);v.hp-=amount;
    if(amount>0 && u.enemy!==v.enemy){
        f.damage=(f.damage||0)+amount;
        f.hits=(f.hits||0)+1;
        f.displayUntil=f.now+1300;
    }
    v.qi=cap(v.qi+Math.ceil(50*amount/v.max),100);
    if(v.cast && v.hp>0){
        delete v.cast;
        push+=64*DATA.balance.cast_interrupt_pushback_percent/100;
        f.info=v.name+" 被打断";
    }
    v.gauge=Math.max(0,v.gauge-push);
    if(!v.hp && v.status.rescue){v.hp=Math.max(1,Math.round(v.max*.5));delete v.status.rescue;}
    if(!v.hp){v.gauge=0;delete v.cast;}
    delete v.status.sleep;
    if(u!==v && secondary){
        u.hp=cap(u.hp-secondary,u.max);
        if(!u.hp){u.gauge=0;delete u.cast;}
    }
    return amount;
}
function buff(u:Row,name:string,rate:number,turns:number){
    u.status[name]={rate,turns};
}
function ratio(u:Row){return u.hp/u.max;}
function restore(u:Row,n:number){u.hp=cap(u.hp+n,u.max);}
function chain(f:Row,u:Row,v:Row,m:Row,damage:number){
    const recipe=DATA.chain;
    const prev=f.last;
    const current={i:u.i,index:f.actors,target:v.i,element:m.element,damage,matched:!u.noSeat && u.seat===m.element};
    if(!recipe.enabled || m.contact==="none" || u.cd>0 || m.noChain)return;
    f.last=current;
    if(!prev || prev.i===u.i || f.actors-prev.index>recipe.gap+1)return;
    const a=f.units[prev.i];
    if(!a.hp || a.cd>0)return;
    const row=recipe.chains.find((r:Row)=>r.enabled && ((r.elements[0]===prev.element && r.elements[1]===m.element)
        || (!r.ordered && r.elements[1]===prev.element && r.elements[0]===m.element)));
    if(!row)return;
    const rate=recipe.stance_percent[Number(prev.matched)+Number(current.matched)]/100;
    const pct=rate*row.percent;
    const harm=row.effect==="damage" || row.effect==="splash";
    if((harm || row.effect==="push" || row.effect==="break") &&
        (!v.enemy || prev.target!==v.i || !damage || !prev.damage))return;
    if(harm && !DATA.chainPower)return;
    const extra=(damage+prev.damage)*pct/100*DATA.chainPower/15;
    switch(row.effect){
      case "push": v.gauge=Math.max(0,v.gauge-.64*pct);break;
      case "damage": hit(f,u,v,extra,0,row.boss_cap_percent/100,true);break;
      case "heal": {const weakest=living(f,false).sort((x,y)=>ratio(x)-ratio(y))[0];restore(weakest,weakest.max*pct/100);break;}
      case "defense": for(const x of living(f,false))buff(x,"defense",pct,row.turns);break;
      case "speed": for(const x of [a,u])buff(x,"speed",pct,row.turns);break;
      case "break": if(!v.boss)buff(v,"defense",-pct,row.turns);break;
      case "splash": {
        let n=0;
        for(const x of living(f,true)){
            if(x===v || n>=row.targets)continue;
            if(row.radius && (!x.position || !v.position ||
                Math.hypot(x.position[0]-v.position[0],x.position[2]-v.position[2])>row.radius))continue;
            hit(f,u,x,extra*Math.pow(row.falloff_percent/100,n++),0,row.boss_cap_percent/100,true);
        }
        break;
      }
    }
    f.last=null;a.cd=u.cd=row.cooldown;
    f.info="连携 · "+row.name+" "+Math.round(rate*100)+"%";
}
function slots(f:Row):string[]{return DATA.forms.slots.map((r:Row)=>r.element);}
function mates(f:Row,r:Row):Row[]{
    return r.actors.map((id:string)=>f.units.find((u:Row)=>u.roleName===id && !u.enemy));
}
function teamCost(u:Row,r:Row){
    return ratio(u)<=r.desperate_hp_ratio?r.desperate_qi_cost:r.normal_qi_cost;
}
function moves(f:Row,u:Row):Row[]{
    const out:Row[]=[{name:"普攻",kind:"attack",target:2}];
    if(!u.enemy){
        if(f.options.combo)for(const r of DATA.combos){
            if(!r.actors.includes(u.roleName))continue;
            const team=mates(f,r);
            if(team.some(x=>!x || !x.hp || x.cast || x.status.silence || x.status.bound || x.status.sleep ||
                x.qi<teamCost(x,r) || x.combo>f.now))continue;
            if(r.requires_low_hp && !team.some(x=>ratio(x)<=r.desperate_hp_ratio))continue;
            if(u.noSeat && r.required_elements.length || !r.required_elements.every((e:string)=>team.some(x=>x.seat===e)))continue;
            out.push({kind:"combo",name:r.name,ref:r.id,target:r.target==="all"?4:2,qi:teamCost(u,r)});
        }
        classicMoves(f,u,out);
        for(const m of DATA.arts)if((m.role===u.roleName && u.level>=m.level || u.arts.includes(m.id))
            && (!m.need || u.swords) && m.qi<=u.qi)out.push(m);
        const book=f.book[u.roleName];
        if(f.options.dual && book)for(const r of DATA.fusions){
            if(r.elements.every((e:string,i:number)=>book.casts[e]>=r.required_casts[i]) && r.mp_cost<=u.mp)
                out.push({name:r.name,kind:"fusion",mp:r.mp_cost,ref:r.id,priority:r.auto_priority,
                    target:["ward","cleanse","haste"].includes(r.preset)?3:["storm","multi","break"].includes(r.preset)?4:2});
        }
        for(const id of u.magic){
            const m=DATA.spells[id];
            if(!m)continue;
            const mp=m.advanced?Math.ceil(u.mana*.90):Math.ceil(m.mp*(!u.noSeat && m.element===u.seat?DATA.forms.element_bonus.same_element_cast_mp_mul:1));
            if(u.mp>=mp)out.push({...m,mp});
        }
    }
    return out.filter(m=>!u.forbidden?.includes(m.id) &&
        (!u.status.seal || (m.kind!=="spell" && m.kind!=="fusion")) &&
        (!u.status.silence || (m.kind!=="art" && m.kind!=="combo")));
}
function candidates(f:Row,u:Row,m:Row):Row[]{
    if(m.kind==="swap")return slots(f).map((seat,i)=>({i,name:DATA.forms.slots[i].name})).filter(v=>slots(f)[v.i]!==u.seat);
    if(m.kind==="item" && m.id>=3000 && m.id<=3011 && m.target===1)
        return living(f,false).filter(x=>m.id<=3005?x.hp<x.max:x.mp<x.mana);
    if(m.id===5002 || m.kind==="item" && m.id>=3029 && m.id<=3031)return f.units.filter((x:Row)=>!x.enemy && !x.hp);
    if(!m.target)return [u];
    const group=living(f,(m.target===1 || m.target===3)?u.enemy:!u.enemy);
    if(u.enemy && m.target===2 && group.some(x=>!x.status.hidden))return group.filter(x=>!x.status.hidden);
    return group;
}
// The manifest declares the complete allowed asset set. Family selection is
// a port-side interpretation; the author supplied hit timing but no per-hit
// sound binding, so do not pass these edits off as recovered DLL behaviour.
const impactSounds:Row={
    HBCut:"HBWE076",HBStamp:"HBWE118",HBShock:"HBWE160",HBBreak:"HBWE163",
    ZMR:"ZMWG001",ZML:"ZMWG001",ZMHole:"ZMWE167",ZMReturn:"ZMWE167",
    N4Hit:"N4WE082",N4Pierce:"N4WE095",N4Slash:"N4WE174",
    SQChord:"N4WD004",SCWave:"N4WD004"
};
function extraCue(f:Row,name:string,target:number,paint=false){
    if(!name || target<0)return;
    const batch=f.cues||(f.cues=[]);
    if(batch.length<8)batch.push(paint?{name,target,style:style(f)}:{name,target});
}
function style(f:Row):number[]{
    return [[35,65,85,100][f.options.quality],f.options.soften?55:100];
}
function fx(f:Row,asset:string,v:Row){
    if(!asset || !DATA.effects.includes(asset))return;
    if(f.cue)extraCue(f,asset,v.i,true);
    else f.cue={name:asset,target:v.i,style:style(f)};
}
function pulse(f:Row,ms:number,side:number){
    const o=f.options;
    if(o.camera){
        const k=o.light ? .5 : 1;
        f.camera=[ms,Math.round(side*40*k),Math.round(16*k),Math.round(o.shake*k)];
    }
}
function combo(f:Row,u:Row,v:Row,m:Row){
    const r=DATA.combos.find((x:Row)=>x.id===m.ref);
    const team=mates(f,r);
    let total=0;
    for(const x of team){
        motion(f,x,1900,"V2H","V2D","P3A");
        x.qi-=teamCost(x,r);x.gauge=0;x.combo=f.now+r.cooldown_ms;
        total+=stat(x,"attack");
    }
    pulse(f,1100,u.i%2?1:-1);
    if(f.options.echo && r.preset==="combo_lingsha_ziying"){
        for(const x of team)extraCue(f,"N4ShadowBlade",x.i,true);
    }
    const pattern=r.preset_hits || [{ms:300,percent:100,asset:"N4Hit"}];
    for(const p of pattern)f.queued.push({at:f.now+p.ms,asset:p.asset,actor:u.i,
        targets:(m.target===4?living(f,true):[v]).map(x=>x.i),power:total*r.power*r.damage_multiplier*p.percent/100,
        push:r.pushback*p.percent/100,limit:r.boss_cap*p.percent/100});
    f.queued.sort((a:Row,b:Row)=>a.at-b.at);
}
function fusion(f:Row,u:Row,v:Row,m:Row){
    const r=DATA.fusions.find((x:Row)=>x.id===m.ref);
    const p=r.preset;
    const group=m.target===3?living(f,false):m.target===4?living(f,true):
        p==="bounce"?[v,...living(f,true).filter(x=>x!==v)].slice(0,r.bounce_percent.length):[v];
    let total=0;
    for(const [i,x] of group.entries()){
        if(p==="ward" || p==="haste")buff(x,"defense",r.defense_percent||20,r.buff_turns);
        if(p==="ward")restore(x,x.max*r.heal_percent/100);
        if(p==="haste")buff(x,"speed",r.speed_percent,r.buff_turns);
        if(p==="cleanse"){delete x.status.poison;buff(x,"regen",r.regen_percent,r.buff_turns);}
        if(m.target===3)continue;
        const power=Math.max(1,stat(u,"spirit")*2.6-stat(x,"defense")*.5)*r.power_percent/100*(r.bounce_percent?.[i]??100)/100;
        const hits=r.hits||1;
        for(let j=0;j<hits;++j)total+=hit(f,u,x,power/hits,r.atb_pushback_percent*.64/hits,1,true);
        if(p==="burst" && !x.boss)x.gauge=0;
        if(p==="break" && !x.boss)buff(x,"defense",-r.defense_percent,r.buff_turns);
        if(p==="burn")buff(x,"burn",Math.max(1,Math.round(power*.2)),r.buff_turns);
    }
    fx(f,p==="ward"?"N4Array":p==="multi"?"N4Slash":"N4Hit",v);
    f.info=m.name+"  "+r.description;
}
// The live frame reflects the resolved equipment, DB and any other MODs.
// Never serialize an extra copy of the static table into battle state.
function affinity(u:Row,key:string,index:number):number {
    return u.affinity?.[key]?.[index] ??
        (u.enemy?DATA.combat.monsters[u.role]?.[key]?.[index]:undefined) ??
        (key==="damage"?1:0);
}
function incoming(f:Row,x:Row,school:string|undefined){
    if(!school || !f.options.seats || x.noSeat || !x.seat)return 1;
    const b=DATA.forms.element_bonus;
    return school===x.seat?b.resist_taken_damage_mul:
        counters[school]===x.seat?b.counter_taken_damage_mul:1;
}
// CombatNormalDamageCalculator: neutral roll, no invented race multiplier.
// Element order is water/fire/thunder/wind/earth. Slot zero in the other
// three tables is physical, so school zero must not be tested for truth.
function elemental(u:Row,x:Row,index:number,multiplier:number){
    const factor=1+(affinity(u,"elements",index)+affinity(x,"elements",(index+1)%5))/100;
    return Math.max(0,DATA.combat.magic*stat(u,"spirit")*multiplier*factor)*affinity(u,"damage",0);
}
function calculated(f:Row,u:Row,x:Row,multiplier:number,school?:string,basic=false){
    const i=school?elements.indexOf(school):-1;
    const magic=i>=0;
    let power:number,extra=0;
    if(magic){
        power=elemental(u,x,i,multiplier)*incoming(f,x,school);
        if(!u.noSeat && u.seat===school)power*=DATA.forms.element_bonus.same_element_cast_damage_mul;
    }else{
        power=Math.max(0,stat(u,"attack")*DATA.combat.attack-stat(x,"defense"))*multiplier*affinity(u,"damage",1);
        if(basic && u.arts.includes(5500) && x.race===1)power*=1.5;
        extra=affinity(u,"additional",0);
        if(basic)for(let n=0;n<5;n++){
            const added=affinity(u,"additional",n+1)+(n===1?u.status.fire?.rate||0:0);
            if(added)extra+=elemental(u,x,n,added/100);
        }
    }
    const resist=affinity(x,"extract",i+1)+(magic?x.status.resist?.rate||0:0);
    const main=(1-resist)*power+extra;
    // 7557 (刃风壁) and 17049 (五灵归宗) set physical reaction to 1.
    const react=!magic && (x.status.mirror || x.swords)?1:affinity(x,"react",i+1);
    if((magic?x.status.screen:x.status.wall) || !x.hp)return 0;
    if(magic && x.status.absorb){restore(x,power);return 0;}
    if(main<=0){
        if(main<0)restore(x,-main);
        return 0;
    }
    return hit(f,u,x,main,0,1,magic,react*power);
}
function shield(x:Row,name:string,turns:number){
    // Skill mutex 41: 界、壁、宁、隐 replace one another.
    for(const key of ["screen","wall","absorb","hidden"])delete x.status[key];
    buff(x,name,1,turns);
}
function standard(f:Row,u:Row,v:Row,m:Row){
    const targets=m.target>=3?living(f,v.enemy):[v];
    const school=m.element;
    let primary=0,total=0;
    if(m.kind==="spell" && f.options.dual && f.book[u.roleName]){
        const c=f.book[u.roleName].casts;c[school]=Math.min(999999,c[school]+1);
    }
    if(m.id===5522){delete u.status.block;u.swords=true;}
    if(m.need)u.swords=false;
    for(const x of targets){
        if(x.enemy===u.enemy){
            if(m.id===5002)restore(x,2000);
            else if(m.id===5001 || m.id===5022)restore(x,x.max*.5);
            else if(m.id===5005)restore(x,x.max*.8);
            else if(m.id===5026)restore(x,x.max);
            else if(m.id===5003)shield(x,"absorb",5);
            else if(m.id===5016)shield(x,"screen",5);
            else if(m.id===5020)buff(x,"mirror",1,3);
            else if(m.id===5023)shield(x,"hidden",3);
            else if(m.id===5028)shield(x,"wall",5);
            else if(m.id===5019)buff(x,"speed",20,5);
            else if(m.id===5013)buff(x,"attack",20,9);
            else if(m.id===5007)buff(x,"fire",35,9);
            else if(m.id===5025)buff(x,"defense",20,9);
            continue;
        }
        // Pure status skills: no HP loss, cast interruption or rage gain.
        if(m.id===5009){buff(x,"defense",-30,3);continue;}
        if(m.id===5015){buff(x,"resist",-.25,3);continue;}
        const magic=m.kind==="spell";
        const factor=magic?DATA.combat.spellScale[m.id]:m.kind==="art"?DATA.combat.ultimate:DATA.combat.physical;
        const loss=calculated(f,u,x,factor,magic?school:undefined,m.kind==="attack");
        if(x===v)primary=loss;total+=loss;
        if(loss && x.hp && (m.id===5017 || m.id===13049))condition(x,"bound",1);
    }
    if(m.kind==="attack")u.qi=cap(u.qi+14,100);
    fx(f,m.advanced?"N4Break":m.kind==="art"?"N4CutL":m.kind==="spell"?"N4Bolt":"",v);
    f.info=u.name+" · "+m.name+" → "+v.name;
    if(f.options.dual && magicContact(m))chain(f,u,v,m,primary);
}
function magicContact(m:Row){return m.kind==="spell" && !!m.contact;}
function releaseCast(f:Row,u:Row,m:Row,index:number){
    const list=candidates(f,u,m);
    const v=list.find(x=>x.i===index)||list[0];
    if(!v)return;
    f.damage=f.hits=0;
    motion(f,u,640,"P3C","V2B");
    f.presentation=480;
    pulse(f,700,u.i%2?1:-1);
    if(m.kind==="fusion")fusion(f,u,v,m);
    else if(m.kind==="enemy")enemySkill(f,u,v,m);
    else standard(f,u,v,m);
}
function order(f:Row,u:Row,m:Row,v:Row){
    ++f.turns;if(!u.enemy)++f.actors;
    if(u.cd>0){--u.cd;m={...m,noChain:true};}
    f.damage=f.hits=0;
    f.focus=-1;u.gauge=0;
    f.presentation=m.kind==="combo" || m.kind==="fusion" || m.kind==="spell" || m.magic?0:380;
    if(m.kind==="guard")motion(f,u,550,"P3G","V2F");
    else if(m.kind==="spell" || m.kind==="fusion" || m.magic)motion(f,u,800,"P3C","V2B");
    else if(m.kind==="attack")motion(f,u,630,"P3A","V2D","C02");
    else if(m.kind==="stunt" || m.kind==="enemy")motion(f,u,840,m.clip,"P3A","V2F");
    else if(m.kind==="art"){
        pulse(f,1100,u.i%2?1:-1);
        motion(f,u,1100,m.advanced?"S71":"T05","S74","S75","V2H");
    }
    else if(m.kind==="item")motion(f,u,420,"P3C","V2G");
    if(m.kind==="combo"){combo(f,u,v,m);f.info="合击 · "+m.name;}
    else if(m.kind==="guard"){u.guard=true;u.qi=cap(u.qi+10,100);f.info=u.name+" 防御";}
    else if(m.kind==="escape"){f.cancel=true;f.info="撤退";}
    else if(m.kind==="swap"){
        const seat=slots(f)[v.i],other=f.units.find((x:Row)=>x.seat===seat);
        if(other){other.seat=u.seat;f.book[other.roleName].seat=other.seat;}
        u.seat=seat;f.book[u.roleName].seat=seat;
        f.info=u.name+" 换至 "+v.name;
    }else{
        u.mp-=m.mp||0;u.qi-=m.qi||0;
        if(m.kind==="item")useItem(f,u,v,m);
        else if(m.kind==="stunt")stunt(f,u,v,m);
        else if(m.kind==="enemy" && !m.magic)enemySkill(f,u,v,m);
        else if(m.kind==="fusion" || m.kind==="spell" || m.magic){
            u.cast={move:m,target:v.i,ms:350+Math.min(1300,5*m.mp)};
            f.info="咏唱 · "+m.name;
        }else standard(f,u,v,m);
    }
}
function consume(f:Row,u:Row){
    u.guard=false;
    for(const [k,v] of Object.entries<Row>(u.status)){
        if(k==="regen")restore(u,u.max*v.rate/100);
        if(k==="poison")u.hp=Math.max(1,u.hp-Math.round(u.max*.05));
        if(k==="burn")u.hp=Math.max(0,u.hp-v.rate);
        if(--v.turns<=0)delete u.status[k];
    }
}
function advance(f:Row,elapsed:number){
    const o=f.options;
    const dt=f.focus>=0?elapsed*(o.active?DATA.balance.atb_active_mode_menu_time_scale:DATA.balance.atb_wait_mode_time_scale):elapsed;
    // Waiting stops new gauges, not already-started actions. Casts due
    // together complete in stable roster order, one dispatch per frame.
    f.now+=elapsed;
    f.presentation=Math.max(0,f.presentation-elapsed);
    for(const u of f.units){
        if(!u.hp || u.i===f.focus)continue;
        if(u.cast){
            u.cast.ms=Math.max(0,u.cast.ms-elapsed);
            if(!u.enemy && !u.cast.sound && u.cast.ms<=o.lead){
                extraCue(f,u.cast.move.target===3?"N4WD004":"N4WE095",u.i);
                u.cast.sound=true;
            }
            continue;
        }
        const tempo=o.speed/10*(u.enemy?scale(f,"speed"):1);
        u.gauge=Math.min(64,u.gauge+dt*tempo*(.012+Math.sqrt(stat(u,"speed"))*.002));
    }
    if(f.queued.length){
        for(const hit of f.queued){
            if(hit.at-f.now>o.lead)break;
            if(!hit.sound){
                extraCue(f,impactSounds[hit.asset],hit.actor);
                hit.sound=true;
            }
        }
        if(f.queued[0].at<=f.now){
            const p=f.queued.shift();let loss=0;
            pulse(f,420,p.actor%2?1:-1);
            if(o.echo && o.quality>0 && p.asset==="N4Slash")
                extraCue(f,"HBTrail",p.actor,true);
            for(const i of p.targets){
                const v=f.units[i];if(!v.hp)continue;
                loss+=hit(f,f.units[p.actor],v,p.power,p.push,p.limit);
                fx(f,p.asset,v);
            }
            if(!f.queued.length)f.presentation=550;
            f.info="合击 · "+p.asset;
        }
        return;
    }
    if(!living(f,true).length || !living(f,false).length)return;
    const caster=f.units.find((u:Row)=>u.hp && u.cast && u.cast.ms<=0);
    if(caster){
        const cast=caster.cast;delete caster.cast;
        releaseCast(f,caster,cast.move,cast.target);
        return;
    }
    if(f.presentation>0 || !dt)return;
    for(const u of f.units){
        if(!u.hp || u.i===f.focus || u.cast)continue;
        if(u.gauge<64 || (!u.enemy && f.focus>=0))continue;
        const skip=u.status.bound || u.status.sleep;
        consume(f,u);
        if(skip){u.gauge=0;f.info=u.name+" 无法行动";++f.turns;continue;}
        if(!u.hp)continue;
        const list=moves(f,u);
        if(u.enemy)decide(f,u,list[0]);
        else if(f.auto || u.status.mad || u.status.confused){
            const chosen=u.status.mad || u.status.confused?list[0]:autoMove(list);
            const targets=candidates(f,u,chosen);
            if(targets.length)order(f,u,chosen,targets[f.turns%targets.length]);
        }else{f.items=false;f.focus=u.i;f.pick=0;f.target=0;f.special="";}
        break;
    }
}
function autoMove(list:Row[]):Row {
    return list.find(x=>x.kind==="combo" || x.advanced) ||
        list.filter(x=>x.kind==="fusion").sort((a,b)=>b.priority-a.priority)[0] || list[0];
}
function command(f:Row,key:number){
    const o=f.options;
    if(key===8)o.active=!o.active;
    if(key===9)f.inspect=!f.inspect;
    if(key===14){f.drawer=!f.drawer;f.effects=false;}
    if(key===29 && f.drawer)f.effects=!f.effects;
    if(key===30){o.camera=!o.camera;if(!o.camera)f.camera=[0,0,0,0];}
    if(key===31)o.light=!o.light;
    if(key===32)o.echo=!o.echo;
    if(key===33)o.soften=!o.soften;
    if(key===34)o.quality=(o.quality+1)%4;
    if(key===35 || key===36)o.shake=Math.min(100,Math.max(0,o.shake+(key===35?5:-5)));
    if(key===37 || key===38)o.lead=Math.min(250,Math.max(0,o.lead+(key===37?10:-10)));
    if(key===15)f.board=!f.board;
    if(key===16 || key===17)o.speed=Math.min(30,Math.max(5,o.speed+(key===16?1:-1)));
    if(key===18 || key===19)o.enemy=Math.min(30,Math.max(5,o.enemy+(key===18?1:-1)));
    if(key===20)o.numbers=!o.numbers;
    if(key===21)o.help=!o.help;
    if(key===22)o.combo=!o.combo;
    if(key===23){
        o.seats=!o.seats;
        for(const x of f.units)if(!x.enemy)x.noSeat=!o.seats;
    }
    if(key===24){
        o.dual=!o.dual;
        if(o.dual)for(const u of f.units)if(f.book[u.roleName])train(u,f.book[u.roleName]);
    }
    if(key===25){
        f.auto=f.demo || !f.auto;
        if(f.auto)f.focus=-1;
    }
    if(key===26)o.file=!o.file;
    if(key>=22 && key<=24){f.last=null;f.pick=f.target=0;f.special="";f.items=false;}
    if(key===8 || key===9 || key>=14)f.info="行动 "+(o.active?"即时":"等待")+" ×"+(o.speed/10).toFixed(1)+
        " 敌精 ×"+f.hpScale.toFixed(2)+" 敌流 ×"+scale(f,"speed").toFixed(2);
}
function detail(f:Row,u:Row,m:Row){
    if(!f.options.help)return "";
    if(m.kind==="combo"){
        const r=DATA.combos.find((x:Row)=>x.id===m.ref);
        return mates(f,r).map(x=>x.name+" 气"+teamCost(x,r)).join(" + ")+(m.target===4?"  敌全体":"  敌单体");
    }
    if(m.kind==="fusion"){
        const r=DATA.fusions.find((x:Row)=>x.id===m.ref);
        return r.elements.map((e:string,i:number)=>DATA.forms.slots.find((x:Row)=>x.element===e).name+
            " "+f.book[u.roleName].casts[e]+"/"+r.required_casts[i]).join("  ")+"  神"+m.mp+" · "+r.description;
    }
    return "";
}
function step(input:Row):Row {
    const f=input.state.roster?openFight(input.state):input.state;
    const old=f.info;
    const o=f.options;
    if(input.key>=8)command(f,input.key);
    if(input.key<0 || (f.focus<0 && input.key<8)){
        const focus=f.focus;
        advance(f,input.dt);
        if(focus>=0)f.focus=f.units[focus].hp?focus:-1;
    }
    const hud:Row[]=[];
    const label=(s:string,x:number,y:number,w:number,h=29,key=-1)=>hud.push([s,x,y,w,h,key]);
    let selection="",highlight=-1,hint="";
    if(f.focus>=0 && !f.units[f.focus].hp)f.focus=-1;
    if(f.focus>=0){
        const u=f.units[f.focus];
        let list=moves(f,u);
        // A closed-over selection must not execute behind a settings page.
        const key=f.drawer?-1:input.key;
        if(key===0){f.items=false;f.pick=0;f.special="";f.target=0;}
        if(key===1 && f.special==="guard" && list.some(x=>x.kind==="item")){f.items=true;f.pick=-1;}
        if(f.items && list.some(x=>x.kind==="item"))list=list.filter(x=>x.kind==="item");
        else f.items=false;
        if(key===1){f.pick=(f.pick+1)%list.length;f.special="";f.target=0;}
        if(key===2)++f.target;
        if(key===11)f.target=0;
        let quick=false;
        if(key===12 || key===13 || key===27 || key===28){
            f.items=false;
            list=moves(f,u);
            const kind=key===12 || key===27?"combo":"fusion";
            const start=f.pick%list.length;
            const found=list.slice(start+1).concat(list.slice(0,start+1)).find(x=>x.kind===kind);
            if(found){f.pick=list.indexOf(found);f.special="";quick=key>=27;}
            else f.info=kind==="combo"?"当前无可用合击":"当前无可用融合";
        }
        if(key===3)f.special="guard";
        if(key===4 && f.escape)f.special="escape";
        if(key===7 && o.seats && f.book[u.roleName]){f.special="swap";f.target=0;}
        const m=f.special?{name:({guard:"防御",escape:"撤退",swap:"换位"} as Row)[f.special],kind:f.special}:list[f.pick%list.length];
        const targets=candidates(f,u,m);
        if(key===10 && targets.length)f.target=(f.target+targets.length-1)%targets.length;
        const v=targets[f.target%targets.length];
        hint=detail(f,u,m);
        highlight=v?.i??-1;
        selection=u.name+"　"+m.name+(m.mp?" 神"+m.mp:m.qi?" 气"+m.qi:"")+" → "+(v?.name||"无目标");
        if((key===5 || quick) && v){order(f,u,m,v);hint="";}
    }
    const reply:Row={};if(f.cue){reply.cue=f.cue;delete f.cue;}
    if(f.cues){reply.cues=f.cues;delete f.cues;}
    if(f.camera){reply.camera=f.camera;delete f.camera;}
    if(f.charge){reply.charge=f.charge;delete f.charge;}
    if(f.motion){reply.motion=f.motion;delete f.motion;}
    if(old!==f.info)reply.notice=f.info;
    const victory=!living(f,true).length,loss=!living(f,false).length;
    if(((victory || loss) && f.presentation<=0 && !f.queued.length) || f.cancel || f.turns>=8192){
        reply.finish={outcome:victory?1:loss?2:3,turns:Math.max(f.turns,1),
            rating:victory?Math.max(1,5-Math.floor(f.turns/8)):0,book:f.book,
            values:f.units.map((u:Row)=>[Math.min(u.hp,u.nativeMax??u.max),u.mp,u.qi])};
        return reply;
    }
    const toggle=(on:boolean)=>on?"开":"关";
    // 313..488 is the independent battle-speed control's touch target.
    label(o.active?"即时 H":"等待 H",8,4,96,40,8);
    label("倍率 Shift",108,4,108,40,9);
    label(f.board?"血条":"阵盘",220,4,86,40,15);
    label("合击",496,4,60,40,12);
    label("融合",560,4,60,40,13);
    label("自动"+toggle(f.auto),624,4,90,40,25);
    label(f.drawer?"收起":"设置",718,4,76,40,14);
    for(const side of [false,true]){
        const units=f.units.filter((u:Row)=>u.enemy===side);
        const target=side?(f.units[highlight]?.enemy?f.units[highlight]:living(f,true)[0]):f.units[f.focus];
        const offset=Math.max(0,Math.floor(units.indexOf(target)/5)*5);
        for(const [i,u] of units.slice(offset,offset+5).entries()){
            const x=side?410:24,y=47+53*i;
            const glyph=u.noSeat?"":DATA.forms.slots.find((a:Row)=>a.element===u.seat)?.name[0]||"";
            label((u.i===f.focus?"▶ ":u.i===highlight?"→ ":"")+glyph+" "+u.name+" "+u.hp+"/"+u.max+(side?"":" 神"+u.mp+" 气"+u.qi),x,y,371);
            if(f.board && !side && f.book[u.roleName]){
                const c=f.book[u.roleName].casts;
                label(o.dual?DATA.forms.slots.map((x:Row)=>x.name[0]+(c[x.element]||0)).join(" "):"已停用修为",x,y+24,370);
                continue;
            }
            const n=Math.floor(u.gauge/4);
            const bar="▰".repeat(n)+"·".repeat(16-n);
            label(!u.hp?"倒下":u.cast?"咏唱 "+u.cast.move.name+" "+Math.ceil(u.cast.ms)+"ms":bar+" "+Math.floor(u.gauge)+"/64"+(u.guard?" 防":""),x,y+24,370);
        }
    }
    const numbers=o.numbers && f.hits && f.now<f.displayUntil?"  实扣 "+f.damage+" / "+f.hits+"击":"";
    label((f.inspect?"本场敌精 ×"+f.hpScale.toFixed(2)+" 敌流 ×"+scale(f,"speed").toFixed(2)+" 行动 ×"+(o.speed/10).toFixed(1)+"  回合 "+f.turns:f.info)+numbers,24,322,750);
    label(f.focus>=0?selection:"等待行动…",24,362,750);
    const items=f.focus>=0 && f.goods.some((a:Row)=>f.stock[a[0]]>0);
    const buttons=["普攻",items && (f.items || f.special==="guard")?"换物品":"换术技","换目标","防御","撤退","确定","原战斗","换位"];
    if(f.drawer){
        const controls:[string,number][]=f.effects?[
            ["运镜 "+toggle(o.camera),30],["轻量 "+toggle(o.light),31],["残影 "+toggle(o.echo),32],["柔光 "+toggle(o.soften),33],
            ["震动 −",36],["震动 "+o.shake+"% +",35],["声音 −",38],["提前 "+o.lead+"ms +",37],
            ["粒子 "+["清简","标准","精细","繁盛"][o.quality],34],["设置",29],["返回",14],["原战斗",6]
        ]:[
            ["走条 −",17],["走条 "+(o.speed/10).toFixed(1)+" +",16],["敌速 −",19],["敌速 "+(o.enemy/10).toFixed(1)+" +",18],
            ["五灵 "+toggle(o.seats),23],["合击 "+toggle(o.combo),22],["融合 "+toggle(o.dual),24],["表倍率 "+toggle(o.file),26],
            ["实扣 "+toggle(o.numbers),20],["说明 "+toggle(o.help),21],["演出",29],["原战斗",6]
        ];
        controls.forEach(([text,key],i)=>label(text,26+(i%4)*190,402+Math.floor(i/4)*60,178,52,key));
    }else{
        for(const [key,name] of buttons.entries()){
            if(key!==6 && (f.focus<0 || key===4 && !f.escape || key===7 && !o.seats))continue;
            label("【"+name+"】",26+(key%4)*190,411+Math.floor(key/4)*73,178,60,key);
        }
        if(hint)label(hint,24,552,750,38);
    }
    reply.labels=hud;reply.state=f;
    reply.waiting=f.focus>=0 && !o.active && !f.queued.length && !f.presentation &&
        !f.units.some((x:Row)=>x.hp && x.cast) && !(f.now<f.displayUntil);
    return reply;
}

// Database-backed action catalogue. All mutable values live in one battle continuation.
function chance(f:Row){
    f.seed=(Math.imul(1664525,f.seed)+1013904223)>>>0;
    return f.seed/4294967296;
}
function motion(f:Row,u:Row,ms:number,...choices:string[]){
    const names=choices.filter(s=>s && /^[a-z0-9_-]{1,32}$/i.test(s)).slice(0,4);
    if(!names.length)return;
    const batch=f.motion||(f.motion=[]);
    if(batch.length<8)batch.push([u.i,ms,names]);
}
function eligible(f:Row,u:Row,m:Row){
    return m && !m.passive && m.qi<=u.qi && m.money<=f.cash &&
        (!m.need || u.swords) && (!m.equip || u.equipment?.includes(m.equip) || f.stock[m.equip]>0) &&
        m.cost.every(([sku,n]:number[])=>(f.stock[sku]||0)>=n) && (m.id!==5509 || f.escape);
}
function classicMoves(f:Row,u:Row,out:Row[]){
    if(!u.status.silence)for(const id of u.arts){
        const a=f.classic[id];
        if(id===5522 || a?.passive || DATA.arts.some((x:Row)=>x.id===id) || !eligible(f,u,a))continue;
        out.push({...a,kind:"stunt"});
    }
    for(const [id,name,target,skill,...effects] of f.goods){
        if(f.stock[id]>0)out.push({id,name:name+" ×"+f.stock[id],target,skill,effects,kind:"item"});
    }
}
function debit(f:Row,m:Row,loot=-1){
    if(m.kind==="item")--f.stock[m.id];
    else {
        for(const [sku,n] of m.cost)f.stock[sku]-=n;
        f.cash-=m.money;
    }
    f.charge=[m.id,loot];
}
function cleanse(x:Row){
    for(const key of Object.keys(x.status))if(badStatus.includes(key) || x.status[key].rate<0)delete x.status[key];
}
const badStatus=["bound","silence","seal","sleep","mad","confused","poison","burn"];
const fiveStats=["attack","defense","speed","luck","spirit"];
function condition(x:Row,k:string,duration:number){
    if(!x.boss)buff(x,k,1,duration);
}
function poison(x:Row,type:number){
    if(!x.boss){buff(x,"poison",type,3);x.hp=Math.max(1,x.hp-Math.round(x.max*.15));}
}
function useItem(f:Row,u:Row,v:Row,m:Row){
    const id=m.id, group=m.target>=3?living(f,v.enemy):[v];
    for(const x of group){
        if(id>=3029 && id<=3031)x.hp=1;
        if(id===3032)for(const key of ["sleep","mad","confused"])delete x.status[key];
        if(id===3033)for(const key of ["bound","seal","silence"])delete x.status[key];
        if(id>=3035 && id<=3039 && x.status.poison?.rate===id-3035)delete x.status.poison;
        if(id===3040){if(x.status.poison)delete x.status.poison;else hit(f,u,x,x.max*2);}
        if(id>=3049 && id<=3054)delete x.status[badStatus[id-3049]];
        if(id===3055)cleanse(x);
        if(id>=3056 && id<=3061)condition(x,badStatus[id-3056],3);
        if(id===3062)buff(x,"mirror",1,3);
        if(id>=3063 && id<=3065)shield(x,["wall","screen","hidden"][id-3063],3);
        if(id>=3068 && id<=3073)poison(x,id===3073?Math.floor(chance(f)*5):id-3068);
        for(const [op,k,delta,k2,second,time] of m.effects){
            if(op===9116){hit(f,u,x,stat(u,"spirit")*2*k,0,1,true);continue;}
            for(const [field,n] of [[k,delta],[k2,second]]){
                if(!n)continue;
                if(field===2 || field===6){
                    const value=Math.abs(n)<=1?(field===2?x.max:x.mana)*n:n;
                    if(field===6)x.mp=cap(x.mp+value,x.mana);
                    else if(value<0)hit(f,u,x,-value);
                    else if(id>=3029 && id<=3031)x.hp=Math.max(1,cap(value,x.max));
                    else restore(x,value);
                }else if(field>=7 && field<=11 && time)buff(x,fiveStats[field-7],100*n,time);
            }
        }
    }
    debit(f,m);fx(f,u.enemy===v.enemy?"N4Array":"N4Hit",v);f.info=u.name+" 用 "+m.name+" → "+v.name;
}
function stunt(f:Row,u:Row,v:Row,m:Row){
    const id=m.id;
    let total=0,loot=-1;
    if(m.need)u.swords=false;
    for(const x of (m.target>=3?living(f,v.enemy):[v])){
        if(id===5505){buff(x,"attack",100,5);buff(x,"defense",-50,5);continue;}
        if(id===5507 || id===5508){
            if(x.loot && chance(f)<.8){loot=x.i;x.loot=false;}
            if(id===5507)continue;
        }
        if(id===5509){f.cancel=true;continue;}
        if(id===5510){total+=hit(f,u,x,2000);continue;}
        if(id===5511){poison(x,Math.floor(chance(f)*5));continue;}
        if(id===5513){restore(x,x.max*.4);continue;}
        if(id===5514){for(const key of fiveStats)buff(x,key,10,3);continue;}
        if(id===5515){cleanse(x);continue;}
        if(id===5516){buff(x,"rescue",1,5);continue;}
        if(id===5517){condition(x,"sleep",3);continue;}
        if(id===5518){if(!x.boss && chance(f)<.5)total+=hit(f,u,x,2*x.max);continue;}
        if(id===5520){x.swords=false;buff(x,"block",20,9);continue;}
        if(id===5503 && !x.boss)buff(x,"speed",-30,5);
        const count=id===5512?6:1;
        for(let i=0;i<count && u.hp && x.hp;i++)total+=calculated(f,u,x,m.scale||1);
    }
    if(m.money || m.cost.length || loot>=0)debit(f,m,loot);
    fx(f,u.enemy===v.enemy?"N4Array":"N4CutL",v);
    f.info=u.name+" · "+m.name+(loot>=0?" 取得战利品":"");
}
function classify(f:Row,u:Row,c:number[]){
    const team=f.units.filter((v:Row)=>v.enemy),opponents=f.units.filter((v:Row)=>!v.enemy);
    const dead=(rows:Row[])=>rows.filter(x=>!x.hp).length/rows.length;
    const turn=u.bouts+1;
    const own=turn===Math.trunc(c[11])?6:c[12]>=1 && turn%Math.trunc(c[12])===0?7:
        ratio(u)<=c[0]?0:ratio(u)>=c[1] && ratio(u)<=c[2]?1:dead(team)>=c[4]?2:
        team.some((x:Row)=>ratio(x)<=c[3])?3:team.some((x:Row)=>ratio(x)>=c[5] && ratio(x)<=c[6])?4:5;
    const other=dead(opponents)>=c[7]?0:opponents.some((x:Row)=>ratio(x)<=c[8])?1:
        opponents.some((x:Row)=>ratio(x)>=c[9] && ratio(x)<=c[10])?2:3;
    return own*4+other;
}
function decide(f:Row,u:Row,attack:Row){
    const rule=f.patterns[u.ai];
    const w=rule?.rates[classify(f,u,rule.config)]||[];
    ++u.bouts;
    const choices=(u.actions||[]).filter((m:Row)=>u.mp>=m.mp && u.qi>=m.qi && !(m.magic?u.status.seal:u.status.silence) &&
        (m.type!==2 || living(f,true).some(x=>x.hp<x.max)) && m.target<=4);
    let move=attack, p=chance(f);
    for(const [column,category] of [[0,2],[1,0],[2,1],[3,-1],[4,-1],[6,3],[7,4],[8,5]]){
        p-=w[column]||0;
        if(p>=0)continue;
        const group=choices.filter((m:Row)=>m.type===category);
        if(group.length)move={...group[Math.floor(chance(f)*group.length)],kind:"enemy"};
        break;
    }
    const targets=candidates(f,u,move);
    const index=chance(f)<(w[11]||0) || move.type===2?
        targets.findIndex(x=>ratio(x)===Math.min(...targets.map(ratio))):Math.floor(chance(f)*targets.length);
    if(targets.length)order(f,u,move,targets[index]);
    else {u.gauge=0;++f.turns;}
}
function enemySkill(f:Row,u:Row,v:Row,m:Row){
    const group=m.target>=3?living(f,v.enemy):[v];
    for(const x of group){
        if(m.skill>=17057 && m.skill<=17061){poison(x,m.skill-17057);continue;}
        if(m.mpDelta)x.mp=cap(x.mp+(Math.abs(m.mpDelta)<=1?x.mana*m.mpDelta:m.mpDelta),x.mana);
        if(x.enemy){
            if(m.type===2 || m.hp>0)restore(x,(m.hp>1?m.hp:x.max*(m.hp||.25)));
            else buff(x,"attack",20,3);
        }else {
            const school=elements[m.school];
            if(m.hp<0)hit(f,u,x,m.hp>=-1?-x.max*m.hp:-m.hp,0,1,!!m.magic);
            else if(school || !m.magic)calculated(f,u,x,m.scale??1,school);
            else hit(f,u,x,Math.max(1,stat(u,"spirit")*(m.scale||1)-stat(x,"defense")*.45),0,1,true);
        }
    }
    fx(f,v.enemy?"N4Array":"N4Hit",v);
    f.info=u.name+" · "+m.name+" → "+v.name;
}
