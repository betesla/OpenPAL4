// Automatic flight presentation only: the game retains the actual destination,
// wait token and arrival. The render thread receives a bounded pose batch.
function init():number{return 0;}
function seats(x:any):any[]{
    const n=x.crew.length,k=Math.max(1,Math.min(x.blades,n));
    let spare=n-k;
    const groups:any[]=[];
    for(let i=0;i<k;i++){
        const extra=Math.min(spare,Math.max(0,(x.seats[i]||1)-1));
        groups.push({count:1+extra,owner:-1,offset:x.offsets[k-1][i].map((p:number)=>p*40)});
        spare-=extra;
    }
    while(spare>0)for(let i=0;i<k&&spare>0;i++)
        if(!x.seats[i] || i===k-1){groups[i].count++;spare--;}
    const used:number[]=[];
    let idx=0;
    for(const g of groups)for(let j=0;j<g.count;j++,idx++)
        if(g.owner<0 && x.crew[idx].equipment){g.owner=idx;used.push(idx);}
    for(const g of groups)if(g.owner<0){
        const any=x.crew.findIndex((p:any)=>!!p.equipment);
        const free=x.crew.findIndex((p:any,i:number)=>p.equipment && !used.includes(i));
        g.owner=free<0?any:free;
        used.push(g.owner);
    }
    return groups;
}
function director(x:any):any{
    if(x.event==="release")return {state:null};
    if(x.event==="loading" || x.event==="handoff")return {state:{landing:x.destination}};
    const groups=x.event==="open"?seats(x):x.state.groups;
    const t=x.progress,cruise=Math.sin(t*Math.PI);
    const speed=x.fast?1:.35+.5*cruise,bank=.13*Math.sin(t*11)*cruise;
    const dt=x.state?Math.min(.1,Math.max(0,(x.elapsed-x.state.prev)*.001)):0;
    const time=(x.state?x.state.time:0)+dt*(x.fast?2.35:1);
    const turn=bank/.4;
    const poses:any[]=[];
    for(const group of groups)for(let seat=0;seat<group.count;seat++){
        const slot=x.crew[poses.length].slot,style=styles[slot];
        const phase=time*style[5]+slot*1.3+seat*.6;
        const sink=style[1]*(.84+.36*speed)+.18*Math.sin(phase)+.35*Math.abs(turn);
        poses.push({phase,sink,lean:style[2]*(.45+.62*speed)+.018*Math.sin(phase),
            twist:style[3]+.033*Math.sin(phase*.7),wrist:slot===0?1:slot===3?0:-1,sway:turn});
    }
    const rise=Math.min(55,Math.max(0,(x.ahead||0)-x.clearance)*.2);
    return {state:{groups,time,prev:x.elapsed},groups,poses,
        speed:x.rate*.01*(x.fast?3.8:1)*(.14+.30*cruise),intensity:speed,
        wind:speed*(.68+.32*speed),pan:bank/.13,aim:35,fov:72,
        path:[0,145+410*cruise+rise,0],attitude:[0,0,bank*180/Math.PI],
        camera:[161+30*groups.length+25*speed,108+32*cruise,.67*cruise*Math.sin(6.28*t)*180/Math.PI]};
}
