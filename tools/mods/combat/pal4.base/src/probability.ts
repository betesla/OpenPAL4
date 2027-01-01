// Combat only passes immutable stats. Reading a rule does not consume RNG.
function probHit(x:{attack:number; defense:number; scale:number; base:number; bonus:number}):{value:number} {
    const delta=(x.attack-x.defense)|0;
    const v=x.base+Math.fround(x.scale*delta)+x.bonus;
    return {value:v>1 ? 1 : v<0 ? 0 : v};
}
function probDodge(x:{attackFirst:number; defenseFirst:number; attackSecond:number; defenseSecond:number;
                      firstScale:number; secondScale:number; base:number; bonus:number}):{value:number} {
    const first=Math.fround(x.firstScale*((x.attackFirst-x.defenseFirst)|0));
    const second=Math.fround(x.secondScale*((x.attackSecond-x.defenseSecond)|0));
    const v=x.base+first+second+x.bonus;
    return {value:v>1 ? 1 : v<0 ? 0 : v};
}
function probCritical(x:{numerator:number; denominator:number; scale:number}):{value:number} {
    const rate=x.scale*(x.numerator/x.denominator);
    return {value:rate>1 ? 1 : rate};
}
function probFloat(x:{property:number}):{value:number} {
    return {value:x.property+Math.fround(0.01)};
}
function probMultiplier(x:{base:number; stat:number; scale:number}):{value:number} {
    const raw=x.base-x.scale*x.stat;
    return {value:raw<0 ? Math.fround(0.01) : raw};
}
function probIndexed(x:{group:number; index:number; threshold:number}):{value:number} {
    const last=x.group===1 ? 5 : x.group===2 ? 6 : 1;
    return {value:x.index<=last ? x.threshold : Math.fround(x.index|0)};
}
