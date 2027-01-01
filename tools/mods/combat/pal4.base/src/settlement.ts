// pal4.rules.settlement@1. Random samples, eligibility and commits belong to the host.
// All 32-bit additions use the same wrap as the native report.
function settleScore(x:{stat:number, increment:number, weight:number}):{value:number} {
    return {value:Math.imul(x.increment,x.weight) >>> 0};
}
function settleLimit(x:{stat:number, score:number, limit:number}):{value:number} {
    const score=x.score|0, limit=x.limit|0;
    return {value:(score>0 ? Math.min(score,limit) : Math.max(score,limit)) >>> 0};
}
function settleThreshold(x:{rank:number, score:number, threshold:number}):{value:number} {
    return {value:x.score>x.threshold ? 1 : 0};
}
function settleCoins(x:{previous:number, low:number, high:number, roll:number}):{value:number} {
    return {value:x.previous+(x.roll*Math.fround(0.001)*(x.high-x.low)+x.low)};
}
function settleMonsterExperience(x:{previous:number, gain:number}):{value:number} {
    return {value:(x.previous+x.gain) >>> 0};
}
function settleDrop(x:{slot:number, item:number, roll:number, probability:number}):{value:number} {
    return {value:x.roll*Math.fround(0.001)<=x.probability ? 1 : 0};
}
function settleRank(x:{rank:number}):{
    count:number,t0:number,t1:number,t2:number,t3:number,t4:number,t5:number,multiplier:number
} {
    const rows=[[4,3,2,1,5,6],[3,2,1,6],[2,1,6],[1],[]];
    const types=rows[x.rank];
    return {count:types.length,t0:types[0]??0,t1:types[1]??0,t2:types[2]??0,
        t3:types[3]??0,t4:types[4]??0,t5:types[5]??0,
        multiplier:Math.fround([1.9,1.6,1.3,1,1][x.rank])};
}
function settlePool(x:{type:number, count:number, roll:number, fullPool:number}):{value:number} {
    const maximum=Math.fround(x.count-(x.fullPool ? 0 : 1));
    return {value:Math.trunc(x.roll*Math.fround(0.001)*maximum)};
}
function settleExperience(x:{slot:number, level:number, amount:number, ready:number,
    inactive:number, focus:number, reserveFactor:number, inactiveFactor:number,
    focusBonus:number}):{value:number} {
    let xp=Math.fround(x.amount);
    if (!x.ready) xp=Math.fround(x.reserveFactor*xp);
    if (x.inactive) xp=Math.fround(x.inactiveFactor*xp);
    if (x.focus) xp=Math.fround((1+x.focusBonus)*xp);
    return {value:xp};
}
