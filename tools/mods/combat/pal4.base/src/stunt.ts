// No actor handles, table writes or inventory IO. Selection is a preview;
// the action owns the accepted charge row through its actual impact.
interface StuntRequirement {
    stunt:number; learned:number; forbidden:number; skill:number; property:number;
}
function stuntAccess(x:StuntRequirement):{allowed:number;needSkill:number;needProp:number} {
    return {allowed:x.learned!==0 && x.forbidden===0 ? 1 : 0,
            needSkill:x.skill!==0 ? 1 : 0,needProp:x.property!==0 ? 1 : 0};
}

interface StuntCharge {
    stunt:number; rage:number; money:number;
    item0:number; count0:number; item1:number; count1:number; item2:number; count2:number;
    item3:number; count3:number; item4:number; count4:number;
}
interface StuntDebit {
    rageDelta:number; moneyDelta:number; d0:number; d1:number; d2:number; d3:number; d4:number;
}
function stuntCharges(x:StuntCharge):StuntDebit {
    // Keep slot order and repeated IDs: the native task emits one event per
    // positive ID, even when the consumed count is zero.
    function material(id:number,count:number):number {return id>0 ? -count : 0;}
    return {rageDelta:-x.rage, moneyDelta:x.money>0 ? -x.money : 0,
            d0:material(x.item0,x.count0),d1:material(x.item1,x.count1),
            d2:material(x.item2,x.count2),d3:material(x.item3,x.count3),
            d4:material(x.item4,x.count4)};
}
