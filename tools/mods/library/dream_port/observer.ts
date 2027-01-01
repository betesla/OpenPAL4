// Observer identity, not dialogue identity. Adapted from 北风7P's
// FirstPerson 0.4.9 focus.h / actor.cpp. Handles are resolved anew per snapshot.
function fieldObserver(x:any,s:any,story:boolean,cycle:boolean):any{
    const ids=["1001","1002","1003","1004"];
    const players=x.actors.filter((a:any)=>a.kind==="player" && a.visible===true &&
        ids.includes(a.role));
    const current=players.find((a:any)=>a.slot===x.controller);
    if(!story){
        s.double=null;
        s.role=current?current.role:null;
        return current;
    }

    // A standby adult may remain enabled at the map origin. During the
    // childhood performance even PageDown must stay with the visible child.
    const npcs=x.actors.filter((a:any)=>a.kind==="npc" && a.visible===true &&
        typeof a.model==="string");
    const previous=s.double;
    const choose=(list:any[])=>list.find((a:any)=>a.handle===previous)||list[0];
    const child=choose(npcs.filter((a:any)=>a.model==="236" || a.model==="236J01"));
    if(!ids.includes(s.role))s.role=current?current.role:ids[x.controller]||null;
    s.double=null;
    if(child){
        s.double=child.handle;
        return child;
    }

    // Cycle by party identity, not by proximity to the cinematic target.
    // Doubles must neither occupy a second cycling slot nor overwrite the pin.
    if(cycle){
        const at=ids.indexOf(s.role);
        for(let step=1;step<=ids.length;step++){
            const next=players.find((a:any)=>a.role===ids[(at+step)%ids.length]);
            if(next){s.role=next.role;return next;}
        }
    }
    const primary=players.find((a:any)=>a.role===s.role);
    if(primary)return primary;
    const doubles=npcs.filter((a:any)=>/^10[1-7]([JT].*)?$/.test(a.model));
    const matching=choose(doubles.filter((a:any)=>protagonist(a)===s.role));
    if(matching){s.double=matching.handle;return matching;}
    const start=ids.indexOf(current?current.role:ids[x.controller]);
    for(let k=0;k<ids.length;k++){
        const next=players.find((a:any)=>a.role===ids[(Math.max(0,start)+k)%ids.length]);
        if(next)return next;
    }
    for(const id of ids){
        const actor=choose(doubles.filter((a:any)=>protagonist(a)===id));
        if(actor){s.double=actor.handle;return actor;}
    }
    return null;
}
