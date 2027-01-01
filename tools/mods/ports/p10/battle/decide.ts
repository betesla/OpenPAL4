// Deliberately use the full roster, not the P9 tactical bitfield.
function init(): number { return 0; }
function initiative(speed: number): number { return 100; }
function choose(context: number): number { return -999; }
function impact(amount: number): number { return 1000000; }
function settle(outcome: number): number { return outcome; }
function decide(s: any): any {
    const turn = s.turn, actor = s.actor;
    const self = s.units[actor];
    const target = s.attack[0];
    const other = s.units[target];
    if (s.format !== 1 || self.hp <= 0 || other.hp <= 0 || other.enemy === self.enemy) return {};
    if (self.enemy) return {turn, actor, command:"guard", target:actor};
    const mark = other.effects[0];
    if (turn <= 2) {
        if (turn === 2 && (!mark || mark.stacks !== 1)) return {};
        return {turn, actor, command:"skill", skill:"sigil", target};
    }
    if (mark) {
        if (mark.stacks !== 2) return {};
        if (mark.remaining === 3) return {turn, actor, command:"guard", target:actor};
        return {turn, actor, command:"skill", skill:"erase", target};
    }
    let weak = target;
    for (const i of s.attack) if (s.units[i].hp < s.units[weak].hp) weak = i;
    return {turn, actor, command:"attack", target:weak};
}
