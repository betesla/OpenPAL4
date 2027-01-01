// A page is in UpgradeData order, filtered by role. -1 retains the incumbent.
// Native code retains every record handle; neither addresses nor fabricated roles cross the ABI.
function growthSelect(x:{role:number,experience:number,best:number,count:number,
    l0:number,x0:number,l1:number,x1:number,l2:number,x2:number,l3:number,x3:number,
    l4:number,x4:number,l5:number,x5:number,l6:number,x6:number,l7:number,x7:number}):{value:number} {
    const levels=[x.l0,x.l1,x.l2,x.l3,x.l4,x.l5,x.l6,x.l7];
    const ends=[x.x0,x.x1,x.x2,x.x3,x.x4,x.x5,x.x6,x.x7];
    let value=-1, best=x.best;
    for (let i=0; i<x.count; i++) {
        if (ends[i]>x.experience && levels[i]<best) {
            value=i;
            best=levels[i];
        }
    }
    return {value};
}
function growthUpper(x:{role:number,level:number,threshold:number}):{value:number} {
    return {value:(x.threshold-1)|0};
}
function growthCarry(x:{role:number,level:number,experience:number,lower:number,upper:number}):{value:number} {
    return {value:Math.min(Math.max(x.experience,x.lower),x.upper)};
}
function growthStats(x:{role:number,level:number,hp:number,rage:number,mp:number,
    attack:number,defense:number,speed:number,luck:number,spirit:number}):{
    hp:number,rage:number,mp:number,attack:number,defense:number,speed:number,luck:number,spirit:number
} {
    // Stock progression takes all eight columns directly from the selected UpgradeData row.
    return {hp:x.hp,rage:x.rage,mp:x.mp,attack:x.attack,defense:x.defense,
            speed:x.speed,luck:x.luck,spirit:x.spirit};
}
function growthRestore(x:{role:number,level:number,slot:number,maximum:number}):{value:number} {
    return {value:x.maximum};
}
function growthLearn(x:{role:number,level:number,stunt:number,required:number}):{value:number} {
    return {value:x.required>0 && x.required<=x.level ? 1 : 0};
}
