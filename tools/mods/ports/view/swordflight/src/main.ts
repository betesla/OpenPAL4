// Keep the game's actual travel vector, threshold, pending destination and script token.
// Move only the rendered sprite off that path. Speed and skip still feed the native integrator.
let active = false, skip = false, drawMarker = false;
let progress = 0, remaining = 0, total = 0;
let cruise = 1, rise = 0;

function init(): number {
    cruise = modSetting("cruise");
    rise = modSetting("lift");
    return 1;
}
function resetFlight(value: number): number {
    active = skip = drawMarker = false;
    progress = remaining = total = 0;
    return value;
}
function accepted(token: number): number {
    if (!modFrame<boolean>(token,{op:"result"}) || !modFrame<boolean>(token,{op:"get",index:0})) return token;
    const self = modFrame<number>(token,{op:"self"});
    const distance = modFrame<number>(token,{op:"read",handle:self,field:"threshold_"});
    if (Number.isFinite(distance) && distance>0) {
        total = remaining = distance;
        progress = 0;
        active = true;
        skip = false;
    }
    return token;
}
function travel(token: number): number {
    if (!active) return token;
    const self = modFrame<number>(token,{op:"self"});
    const path = modFrame<number[]>(token,{op:"read",handle:self,field:"travel_"});
    const done = Math.hypot(path[0],path[1]);
    progress = Math.min(1,done/total);
    remaining = Math.max(0,total-done);
    return token;
}
function flightStep(token: number): number {
    if (!active) return token;
    // The game calls this once per axis, with velocity normalized to length 0.1.
    // Use exactly the same gain on both axes. No synthetic arrival or map event.
    const step = modFrame<number>(token,{op:"result"});
    const delta = modFrame<number>(token,{op:"get",index:1});
    if (delta>0 && Number.isFinite(delta)) {
        const toEnd = Math.max(1,remaining/(delta*0.1)+0.001);
        const boost = 1+(cruise-1)*Math.sin(Math.PI*progress);
        modFrame(token,{op:"return",value:step*(skip ? toEnd : Math.min(toEnd,boost))});
    }
    return token;
}
function finished(token: number): number {
    if (active && modFrame<boolean>(token,{op:"result"})) resetFlight(0);
    return token;
}
function worldKey(token: number): number {
    if (active) {
        const key = modFrame<number>(token,{op:"get",index:0});
        if (key===1 || key===28) skip = true;
    }
    return token;
}
function mapDraw(token: number): number {
    drawMarker = false;
    if (active) {
        const view = modFrame<number>(token,{op:"get",index:0});
        drawMarker = modFrame<boolean>(token,{op:"read",handle:view,field:"flying"});
    }
    return token;
}
function endMapDraw(value: number): number {
    drawMarker = false;
    return value;
}
function glide(token: number): number {
    if (drawMarker && modFrame<string>(token,{op:"get",index:0})==="ImgRole") {
        const pos = modFrame<number[]>(token,{op:"get",index:1});
        const arc = Math.sin(Math.PI*progress);
        pos[1] -= Math.min(rise,Math.max(0,pos[1]-8))*arc;
        modFrame(token,{op:"set",index:1,value:pos});
    }
    return token;
}
