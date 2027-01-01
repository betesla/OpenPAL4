// 北风7P 1.1.3 formation_motion + flyby: route-clock rigid carrier transforms.
// The world map remains authoritative, including on skips and slow devices.
function clamp(n:number,l:number,h:number):number{return Math.max(l,Math.min(n,h));}
function ramp(t:number,a:number,b:number):any{
    const q=clamp((t-a)/(b-a),0,1),u=q*(1-q);
    return {v:q*q*q*(10+q*(6*q-15)),s:16*u*u};
}
function motion(g:any[],i:number,t:number,d:number,speed:number,bank:number):any{
    const m=g[i],b=m.offset;
    if(g.length<2||t<=.03||t>=.97)return {offset:b,angles:[0,0,0]};
    const j=.014*i,amp=ramp(t,.03+j,.225+j).v*(1-ramp(t,.76-j,.97-j).v)*Math.min(1,d/7);
    const phase=(n:number)=>t*d*(.98+.096*n)+2.17*n;
    const lane=(n:number)=>{
        const x=g[n].offset[0]/40;
        let r=0;for(const o of g)if(o.offset[0]<g[n].offset[0])r++;
        return x+ramp(t,.03,.18).v*(1-ramp(t,.845,.97).v)*(r-(g.length-1)*.5)*.19+amp*.058*Math.sin(phase(n));
    };
    const a=phase(i),ag=1/(1+.24*(m.count-1)),c=amp*ag*(.72+.28*speed);
    const cue=amp*bank*(1-ramp(t,.22,.29).v+ramp(t,.645,.72).v);
    const fore=Math.min(.33,1.04-Math.abs(b[2]/40)),turn=clamp(b[0]/40*cue,-1,1);
    let x=lane(i),y=b[1]/40+amp*ag*.116*Math.sin(a*.79+.73);
    let z=b[2]/40+fore*(amp*ag*Math.sin(a*.66-1.1)*(1-Math.abs(turn))+turn);
    let yaw=c*.014*Math.cos(a)+(.043-.032*i)*cue,roll=c*(.019*Math.cos(a+.47)-.028*bank)+(.034-.025*i)*cue;
    let pitch=c*.012*Math.cos(a*.79+.73);
    if(i<2&&d>=10.5){
        const o=g[1-i],high=m.count!==o.count?m.count<o.count:b[2]<o.offset[2];
        const up=ramp(t,.13,.29),down=ramp(t,.645,.8),pass=ramp(t,.29,.435),back=ramp(t,.5,.645);
        const lift=up.v-down.v,steer=(b[0]<o.offset[0]?1:-1)*(pass.s-back.s)*ag*10.5/d;
        x+=(lane(1-i)-x)*(pass.v-back.v);
        y+=((high?2.35:-.22)-y)*lift;
        z+=((high?-.18:.55)+.16*Math.sin(a*.72)-z)*lift;
        yaw+=.068*steer;roll+=.082*steer;pitch+=ag*10.5/d*(high?.054:-.014)*(up.s-down.s);
    }
    return {offset:[40*x,40*y,40*z],angles:[pitch*57.296,yaw*57.296,roll*57.296]};
}
function director(x:any):any{
    if(x.event==="release")return {state:null};
    if(x.event==="loading"||x.event==="handoff")return {state:{landing:x.destination}};
    const groups=x.event==="open"?seats(x):x.state.groups,t=x.progress,cruise=Math.sin(t*Math.PI);
    const length=x.length||1,d=clamp(length/1350,6,19)*100/x.rate;
    const speed=x.fast?1:.35+.5*cruise;
    const dt=x.state?clamp((x.elapsed-x.state.prev)*.001,0,.1):0;
    const time=(x.state?x.state.time:0)+dt*(x.fast?2.35:1);
    const side=x.from<x.destination?1:-1;
    const bend=Math.min(300,.11*length)*side;
    const slope=4*bend*(1-2*t)/length;
    const bank=.20*cruise*side,turn=bank/.4;
    const poses:any[]=[],carriers:any[]=[];
    let longest=1;
    for(const group of groups){
        longest=Math.max(longest,group.count);
        carriers.push(motion(groups,carriers.length,t,d,speed,bank));
        for(let seat=0;seat<group.count;seat++){
            const slot=x.crew[poses.length].slot,style=styles[slot];
            const phase=time*style[5]+slot*1.3+seat*.6;
            poses.push({phase,sink:style[1]*(.84+.36*speed)+.18*Math.sin(phase)+.35*Math.abs(turn),
                lean:style[2]*(.45+.62*speed)+.018*Math.sin(phase),twist:style[3]+.033*Math.sin(phase*.7),
                wrist:slot===0?1:slot===3?0:-1,sway:turn});
        }
    }
    const rise=clamp(((x.ahead||0)-x.clearance)*.2,0,55);
    const res:any={state:{groups,time,prev:x.elapsed},groups,poses,carriers,
        speed:x.rate*.01*(x.fast?3.8:1)*(.14+.30*cruise),intensity:speed,wind:speed*(.68+.32*speed),
        pan:turn,aim:35,fov:72,path:[4*bend*t*(1-t),145+410*cruise+rise,0],
        attitude:[0,Math.atan(slope)*57.296,bank*57.296],
        camera:[161+30*groups.length+25*speed,108+32*cruise,.67*cruise*Math.sin(6.28*t)*57.296]};
    const elapsed=(t-.5)*d,half=Math.min(1.92,d*.119),n=groups.length;
    if(d>=7.5&&length>=12500&&x.aspect>=1&&Math.abs(elapsed)<=half){
        const crossing=n>1&&d>=10.5,room=[0,0,1.5,2.2,3.1][n]+.86*(longest-1);
        const gap=(4.25+room+(crossing?.94:0))*Math.max(1,1.53/x.aspect);
        const v=Math.min(3.96*gap,30)*40,u=Math.abs(elapsed)/half,b=clamp(u-.6,0,.3);
        const pan=Math.min(u,.6)+b-b*b/.60;
        res.flyby=[bend,v*elapsed,side*gap*40,(side<0?1.38:.43)*40,Math.sign(elapsed)*pan*half*.86*v];
        res.aim=(crossing?1.96:n>1?1.04:.87)*40;res.fov=(n>1?.84:.76)*57.296;
        res.attitude=[0,0,0];
    }
    return res;
}
