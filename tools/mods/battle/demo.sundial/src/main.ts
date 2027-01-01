function init(): number { return 0; }

// One round, slowest first. Stable roster order breaks exact ties.
function initiative(speed: number): number {
    return 1000001 - Math.min(1000000, speed);
}

function choose(context: number): number {
    const hp = context & 127;
    const mp = (context >> 7) & 127;
    if (hp < 30 && mp > 50) return 2;
    return mp > 0 ? 1 : 0;
}

function impact(amount: number): number { return Math.min(1000000, amount + 3); }
function settle(outcome: number): number { return outcome; }
