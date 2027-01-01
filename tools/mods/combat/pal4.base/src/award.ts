// pal4.rules.award@1: a successful drop or a selected rank item is
// one unit. Random draws and merging identical entries stay in the host.
function awardCount(x:{origin:number,item:number,roll:number,slot:number,state:number,pool:number}):{count:number} {
    return {count:1};
}

// The experience coefficient and its float rounding belong to settlement.
function awardEligibility(x:{slot:number,level:number,amount:number,ready:number,
    inactive:number,focus:number,defeated:number}):{allowed:number} {
    return {allowed:!x.defeated && x.level<99 ? 1 : 0};
}
