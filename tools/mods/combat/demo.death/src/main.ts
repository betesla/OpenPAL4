function init():number { return 0; }

// In an isolated campaign: monsters die normally even when armed. Players
// still spend their one-shot effect, but stand up with half the new HP cap.
function lastStand(x:{requested:number,reviveState:number,healthState:number,player:number}):
    {revive:number,hpBasis:number,consumeSkill:number} {
    if(x.requested===3 && x.reviveState===1 && x.player===1)
        return {revive:1,hpBasis:5000,consumeSkill:7432};
    return {revive:0,hpBasis:0,consumeSkill:0};
}
