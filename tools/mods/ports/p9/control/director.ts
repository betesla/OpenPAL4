// Author reducer: choose point-and-walk, cursor-follow or steer a local carrier.
// The optional autonomous exercise is emitted into a separate signed package.
function init():number{return 0;}
function carrier():any[]{
    const triangles:any[]=[];
    function face(a:any,b:any,c:any,color:any):void{
        triangles.push([a,b,c,color],[c,b,a,color]);
    }
    for(const sign of [-1,1]){
        const tail=[0,0,-58],nose=[0,0,85],edge=[sign*10,-1,28],base=[sign*9,-1,-44];
        face(tail,nose,edge,[.83,.94,1]);
        face(tail,edge,base,[.19,.62,.73]);
        face(base,[sign*24,2,-53],[0,0,-35],[1,.71,.32]);
        face(nose,edge,[sign*13,-2,10],[.14,.42,.54]);
        face(tail,[sign*4,0,-57],[0,0,-85],[.63,.23,.17]);
    }
    return triangles;
}
function director(x:any):any{
    const s=x.state||{follow:false,t:0,attempt:0,walked:false};
    const out:any={state:s};
    const p=x.pointer;
    const button=(name:string)=>x.action===name || x.buttons.includes(name);
    if(exercise){
        s.t+=x.dt;
        out.poll=true;
        if(!x.air){
            if(!s.start)s.start=x.position;
            if(x.navigating)return out;
            if(s.t<.15)return out;
            const moved=Math.hypot(x.position[0]-s.start[0],x.position[2]-s.start[2]);
            // Inspection view may face a wall. Sample open ground to the sides
            // and in front of the feet rather than clicking through the actor.
            const targets=[[.31,.79],[.38,.92],[.29,.68],[.41,.96],[.55,.95],
                           [.66,.91],[.48,.99],[.24,.62],[.7,.8],[.56,.66],[.44,.7],[.52,.78]];
            if(x.query && x.query.kind==="reached" && moved>2)s.walked=true;
            if(!s.walked && s.attempt<targets.length){out.pick=targets[s.attempt++];return out;}
            if(!s.walked){out.poll=false;return out;}
            if(s.launching && ++s.retries>2){out.poll=false;return out;}
            s.launching=true;if(!s.retries)s.retries=0;
            x.action="fly";s.t=0;
        }else if(s.t>.95){x.action="fly";out.poll=false;}
    }
    if(x.action==="cancel"){out.cancel=true;return out;}
    if(x.action==="fly" && x.air){out.land=true;return out;}
    if(x.air || x.action==="fly"){
        if(!x.air){out.takeoff=true;out.mesh=carrier();out.height=exercise?(s.retries?12:25):46;}
        const up=button("up") || button("jump");
        const y=exercise?(s.t<.35?26:0):up?120:button("down")?-120:0;
        out.velocity=exercise?[0,y,s.t>.32&&s.t<.65?-36:0]:[x.axis[0]*185,y,x.axis[1]*185];
        out.turn=Math.max(-120,Math.min(120,-170*p.dx));out.pitch=Math.max(-75,Math.min(75,110*p.dy));
        return out;
    }
    if(x.action==="mode"){s.follow=!s.follow;return out;}
    if(x.right)return out;
    if(!s.follow){
        if(p.pressed)out.pick=[p.x,p.y];
        return out;
    }
    if(p.pressed || p.held){
        const angle=Math.atan2(.5-p.x,.5-p.y)*180/Math.PI;
        out.turn=p.pressed?angle:Math.max(-160,Math.min(160,angle*.59*x.dt-180*p.dx));
        out.face=true;out.walk=p.held && !p.pressed;
    }
    return out;
}
