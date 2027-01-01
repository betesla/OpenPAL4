function init(): number { return 1; }

// The host owns native effect lifetime. Return world positions, never handles.
function illuminate(frame:any):any {
    const lights:any[]=[];
    let remaining=frame.rayBudget;
    const t=frame.seconds;
    const anchor=frame.combat?(frame.actors[0]?.position):frame.leader;
    if(anchor && frame.remaining>0 && remaining>=2){
        const pulse=0.5+0.5*Math.cos(t*2.1);
        lights.push({position:[anchor[0]+62*Math.cos(t),anchor[1]+34,anchor[2]+62*Math.sin(t)],
                     radius:138,power:1.25+pulse,color:[0.18+pulse*0.27,0.45,1],
                     emitter:6,samples:2,shadow:0.95});
        remaining-=2;
    }
    for(const e of frame.effects){
        if(lights.length>=frame.remaining || remaining<2)break;
        if(e.cast)continue; // the host tracks the attached spell separately
        lights.push({position:[e.position[0],e.position[1]+16,e.position[2]],
                     color:[0.96,0.24,0.065],radius:145,power:1.7,
                     shadow:0.85,emitter:7,samples:2});
        remaining-=2;
    }
    return {lights};
}
