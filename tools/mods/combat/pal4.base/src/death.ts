// EAST_E death branch (52ED50). Basis points apply to the cap AFTER
// consuming EAST_F. The host owns the property chain and notification order.
function deathDecision(x:{requested:number,reviveState:number,healthState:number,player:number}):
    {revive:number,hpBasis:number,consumeSkill:number} {
    if(x.requested===3 && x.reviveState===1)
        return {revive:1,hpBasis:10000,consumeSkill:7432};
    return {revive:0,hpBasis:0,consumeSkill:0};
}
