// The host supplies the wine outcome. No writes to the vanilla script stack.
function init():number{return 0;}
function trial(a:any):any {
    let state=host.services({op:"service.state.get"}).result;
    if(a.op==="enter"){
        if(state.phase!=="idle" && state.phase!=="exit" && state.phase!=="lost")throw Error("Trial in progress");
        if(a.jars<99 && !a.winePassed)throw Error("Wine gate is closed");
        if(a.leader===undefined||a.leader>2)throw Error("Missing original leader");
        state={phase:"lines",leader:a.leader,full:a.jars>=99,index:0};
    }else if(a.op==="battle"){
        if(state.phase!=="battle"||typeof a.victory!=="boolean")throw Error("No combat result");
        state.phase=a.victory?"lines":"lost";
    }else if(a.op!=="next"||state.phase!=="lines")throw Error("Not awaiting a line");
    let event:any;
    if(state.phase==="lost")event={type:"gameOver"};
    else if(state.index===dialogue.length){
        state.phase="exit";
        event={type:"return",leader:state.leader,team:[0,1,2],global_mvar:61003,arena:["M10","10","",true]};
    }else{
        if(state.index===(state.full?4:3))state.index++;
        const item=dialogue[state.index++];
        event={type:"line",...item};
        if(state.index===roomStart)event.then={arena:["Q03","TD09","TD09",false],leader:0};
        if(state.index===battleStart){
            state.phase="battle";
            event.then={battle:"M04",monster:2586,count:1,team:[0],fullHP:true,fullMP:true,rows:trialRows};
        }
    }
    host.services({op:"service.state.set",value:state});
    return event;
}
