// The VM sees previous completed camera-frame observations, never live tasks.
function fight(x:any,s:any):any{
    const c=x.combat;
    if(c && (c.schema!==1 || !c.valid))return {state:s,yield:true};
    if(!s.battle || s.battle.epoch!==(c?c.encounter:0))s.battle={epoch:c?c.encounter:0};
    const b=s.battle;
    const models=x.actors.filter((a:any)=>a.kind==="battle" && a.visible!==false);
    const reader=Object.keys(x.health).length>0;
    const friends=models.filter((a:any)=>c
        ? x.health[a.slot]>0 && [1001,1002,1003,1004].includes(c.roles[a.slot])
        : reader?x.health[a.slot]>0:!!protagonist(a));
    const enemies=models.filter((a:any)=>c?c.enemyHp[a.slot]>0:
        reader?x.health[a.slot]===undefined:!protagonist(a));
    if(!friends.length || !enemies.length)return {state:s,yield:true};
    if(c && c.partyOrder)friends.sort((a:any,d:any)=>c.partyOrder.indexOf(a.slot)-c.partyOrder.indexOf(d.slot));
    const member=(slot:number)=>friends.find((a:any)=>a.slot===slot);
    const source=member(x.acting);
    const mode=c?c.mode:(source?"action":"idle");
    const acting=mode==="action";
    const control=mode==="command" || mode==="select";
    const old=member(b.last);
    if(acting && source)b.lastAction=source.slot;
    const controlled=x.actors.find((a:any)=>a.kind==="player" && a.slot===x.controller);
    const leader=c && controlled && friends.find((a:any)=>String(c.roles[a.slot])===controlled.role);
    const held=member(b.lastAction)||old||leader||friends[0];
    let view=acting || mode==="reaction" ? held : (control && source)||old||leader||friends[0];
    if(x.action==="cycle" && mode==="idle")
        view=friends[(friends.indexOf(view)+1)%friends.length];
    if(!old || old.slot!==view.slot){
        b.hitAt=null;b.hit=null;b.home=null;b.reacting=false;
    }
    b.last=view.slot;
    // Commands may target another ally. During hostile actions do not look
    // out of the opponent's eyes: face that actor from the last party view.
    const hostile=enemies.find((a:any)=>a.slot===x.acting);
    const intended=[...enemies,...friends].find((a:any)=>a.slot===x.combatTarget && a!==view);
    const aim=hostile||intended;
    const height=aim && member(aim.slot)?56:43;
    const normal=aim?aimAt(aim,height):[0,1,2].map((i:number)=>
        enemies.reduce((sum:number,a:any)=>sum+a.position[i],0)/enemies.length+(i===1?43:0));
    const result:any={state:s,slot:view.slot,target:normal};
    if(c && aim){result.aimSlot=aim.slot;result.aimHeight=height;}
    const hits=c?c.wounded:x.hurt.map((v:any)=>v.slot);
    const hit=friends.find((a:any)=>a.slot!==view.slot && hits.includes(a.slot) &&
        (!c || (c.heads[a.slot] && c.roles[a.slot]!==c.roles[view.slot])));
    const onset=!!hit && !b.reacting;
    b.reacting=!!hit;
    if(c && c.manual){b.hit=null;return result;}
    const since=b.hitAt==null?Infinity:(x.elapsed-b.hitAt)>>>0;
    if(onset && since>=1050){
        const point=c?c.heads[hit.slot].slice():aimAt(hit,56);
        if(c)point[1]-=5;
        const from=c && c.heads[view.slot]?c.heads[view.slot].slice():aimAt(view,60);
        from[1]+=4.6;
        const dx=point[0]-from[0], dz=point[2]-from[2], flat=Math.hypot(dx,dz);
        const home=Math.atan2(normal[0]-from[0],normal[2]-from[2]);
        const delta=Math.atan2(dx,dz)-home;
        const yaw=Math.atan2(Math.sin(delta),Math.cos(delta));
        if(!c)s.hit=point; // v1 camera hosts without an action snapshot
        if(flat>=22 && flat<=1000 && Math.abs(yaw)<=2*Math.PI/3){
            b.hitAt=x.elapsed;b.hit=point;b.home=home;b.yaw=yaw;
            b.pitch=Math.min(15*Math.PI/180,Math.max(-22*Math.PI/180,
                Math.atan2(point[1]-from[1],flat-8.7)));
            b.startPitch=Math.atan2(normal[1]-from[1],Math.hypot(normal[0]-from[0],normal[2]-from[2]));
            b.from=from;
        }
    }
    if(b.hit){
        const d=(x.elapsed-b.hitAt)>>>0;
        if(d>=780)b.hit=null;
        else{
            const t=Math.min(1,d/215,(780-d)/305),w=t*t*(3-2*t);
            const yaw=b.home+w*b.yaw, pitch=b.startPitch+w*(b.pitch-b.startPitch);
            const from=c && c.heads[view.slot]?c.heads[view.slot]:b.from;
            result.target=[from[0]+120*Math.sin(yaw), from[1]+120*Math.tan(pitch),
                           from[2]+120*Math.cos(yaw)];
            delete result.aimSlot;delete result.aimHeight;
        }
    }
    return result;
}
