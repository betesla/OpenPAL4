// Free exploration flight, Aither 0.1.21 / VK. The host owns movement,
// cancellation, the current inventory and real actor/weapon resources.
function init():number{return 0;}
function director(x:any):any{
    const out:any={state:null};
    const key=x.action.split("_")[0];
    if(key==="home" && x.air)return {cancel:true,state:null};
    if(key==="toggle" && x.air)return {land:true,state:null};
    if(!x.air && key!=="toggle")return out;
    const has=(n:string)=>x.buttons.includes(n+"_1")||x.buttons.includes(n+"_2");
    let side=(has("right")?1:0)-(has("left")?1:0);
    let ahead=(has("forward")?1:0)-(has("back")?1:0);
    if(!ahead && !side && !x.keyboard){
        side=x.axis[0];ahead=x.axis[1];
    }
    const norm=Math.max(1,Math.hypot(side,ahead));
    if(!x.air){out.takeoff=true;out.height=46;out.carrier=true;}
    out.velocity=[side*215/norm,has("up")?150:has("down")?-150:0,ahead*215/norm];
    out.pitch=Math.max(-75,Math.min(75,110*x.pointer.dy));
    out.turn=Math.max(-120,Math.min(120,-170*x.pointer.dx));
    return out;
}
