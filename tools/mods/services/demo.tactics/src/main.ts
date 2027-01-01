// Discrete guard/penetration, not a multiplier on the original damage.
// The framework knows a service name, never the package implementing it.
interface Strike {attack_stat:number; defense_stat:number; apply_half:boolean}
function init(): number {return 0;}
function physical(input: Strike): {main:number,secondary:number} {
    const guard = Math.floor(Math.max(0,input.defense_stat) / 12);
    const piercing = Math.max(1,Math.ceil(input.attack_stat / 10) - guard);
    const pips = modService("combat.chain","strike",piercing);
    return {main: -Math.max(1,pips) * (input.apply_half ? 3 : 6), secondary: 0};
}
