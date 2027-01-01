// Camera policy. Reducer state is scoped to this signed generation; all actor
// IDs are resolved again on each frame, never dereferenced by the mod.
function init():number{return 0;}
function lengthTo(a:number[],b:number[]):number{
    return Math.hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
}
function aimAt(a:any,dy:number):number[]{return [a.position[0],a.position[1]+dy,a.position[2]];}
function protagonist(a:any):string{
    if(a.kind==="player")return a.role;
    const models:any={"101":"1001","102":"1001","103":"1002","104":"1002","105":"1004","106":"1003","107":"1003"};
    return models[a.model.slice(0,3)]||"";
}
function fight(x:any,s:any):any{
    const models=x.actors.filter((a:any)=>a.kind==="battle");
    const reader=Object.keys(x.health).length>0;
    const friends=models.filter((a:any)=>reader?x.health[a.slot]>0:!!protagonist(a));
    const enemies=models.filter((a:any)=>reader?x.health[a.slot]===undefined:!protagonist(a));
    if(!friends.length || !enemies.length)return {state:s,yield:true};
    const source=friends.find((a:any)=>a.slot===x.acting);
    const hit=friends.find((a:any)=>a.slot!==s.last && (x.hurt.some((h:any)=>h.slot===a.slot) ||
        (s.hp && x.health[a.slot]<s.hp[a.slot])));
    let view=friends.find((a:any)=>a.slot===s.last)||friends[0];
    if(source && !hit)view=source;
    if(x.action==="cycle"){
        view=friends[(friends.indexOf(view)+1)%friends.length];s.chosen=view.slot;s.choseAt=x.acting;
    }
    if(s.choseAt!==x.acting)s.chosen=null;
    view=friends.find((a:any)=>a.slot===s.chosen)||view;
    s.last=view.slot;s.hp=x.health;
    const foe=enemies.sort((a:any,b:any)=>lengthTo(a.position,view.position)-lengthTo(b.position,view.position))[0];
    if(hit && (!s.hitAt || x.elapsed-s.hitAt>1050)){
        s.hitAt=x.elapsed;s.hit=aimAt(hit,56);
    }
    const d=x.elapsed-s.hitAt;
    let target=aimAt(foe,43);
    if(d>=0 && d<780){
        const t=Math.min(1,d/215,(780-d)/305),w=t*t*(3-2*t);
        target=target.map((v:number,i:number)=>v+(s.hit[i]-v)*w);
    }
    return {state:s,slot:view.slot,target};
}
function director(x:any):any{
    const s=x.state||{inset:defaultInset};
    if(x.event==="battle")return fight(x,s);
    const story=x.event==="story",cycle=x.action==="cycle";
    const roles=x.actors.filter((a:any)=>a.kind==="player" || (story && a.kind==="npc" && protagonist(a)));
    const leader=roles.find((a:any)=>a.kind==="player" && a.slot===x.controller);
    if(!roles.length)return {state:s,yield:true};
    if(!story || !s.role)s.role=protagonist(leader||roles[0]);
    const matching=roles.filter((a:any)=>protagonist(a)===s.role);
    let hero=matching.find((a:any)=>a.visible)||matching[0]||leader||roles[0];
    if(story && cycle){hero=roles[(roles.indexOf(hero)+1)%roles.length];s.role=protagonist(hero);}
    if(x.action==="inset")s.inset=!s.inset;
    const u=Math.min(1,Math.max(0,(-x.pitch-45)/36));
    const collar=!story && eye.collars.includes(hero.slot)?u*u*(3-2*u):0;
    const result:any={state:s,observer:hero.handle,fov:x.fov,zoom:.15,blend:.18,reset:!story&&cycle,
        lift:collar,ahead:(story?0:eye.stable)-collar*(6.3-1.4*Math.min(1,Math.max(0,(x.fov-90)/20)))};
    const speaker=x.speaker.toLowerCase();
    const others=x.actors.filter((a:any)=>a.handle!==hero.handle && a.visible && a.kind!=="battle" &&
        lengthTo(hero.position,a.position)>12);
    const score=(a:any)=>lengthTo(x.target,aimAt(a,57))+(speaker && a.model && speaker.includes(a.model.toLowerCase())?-300:0);
    const subject=others.sort((a:any,b:any)=>score(a)-score(b))[0];
    const look=subject && score(subject)<160?aimAt(subject,57):x.target;
    if(story && (!x.manual || x.elapsed-x.manual>1300)){
        result.target=look;
        const dist=lengthTo(aimAt(hero,60),look);
        if(dist>15 && !x.blocked)result.fov=Math.min(x.fov,Math.max(30,360/Math.PI*Math.atan(95/dist)));
    }
    if(s.inset || (story && subject && x.blocked)){
        const target=s.inset?aimAt(hero,50):look;
        const dir=x.forward;
        result.viewport={target,eye:[target[0]+dir[0]*134,target[1]+11,target[2]+dir[2]*134],
            fov:47,rect:[.67,.12,.30,.30]};
    }
    return result;
}
