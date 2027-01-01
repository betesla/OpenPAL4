// New isolated campaign: one successful candidate pays two units.
// This changes neither the hit test nor which item the native pool picks.
function init(): number { return 0; }
function doubleLoot(x:{origin:number,item:number,roll:number,slot:number,state:number,pool:number}):{count:number} {
    return {count:2};
}
function noExperience(x:{slot:number,level:number,amount:number,ready:number,
    inactive:number,focus:number,defeated:number}):{allowed:number} {
    return {allowed:0};
}
