interface PhysicalRoll {
    lower: number;
    upper: number;
    sample: number;
}

interface PhysicalElement {
    stat: number;
    bonus: number;
    scaling: number;
    attacker_element: number;
    defender_element: number;
    roll: PhysicalRoll;
    actor_factor: number;
}

interface PhysicalInput {
    attack_stat: number;
    scaling: number;
    defense_stat: number;
    roll: PhysicalRoll;
    actor_factor: number;
    target_factor: number;
    secondary_factor: number;
    reduction: number;
    apply_half: boolean;
    half: number;
    bonus: number;
    elements: PhysicalElement[];
}

interface DamagePair {
    main: number;
    secondary: number;
}

function init(): number {
    return 0;
}

function interpolate(roll: PhysicalRoll): number {
    let first = roll.lower, second = roll.upper;
    if (first > second) [first, second] = [second, first];
    return Math.fround((roll.sample % 1000) * 0.001 * (second - first) + first);
}

function physical(input: PhysicalInput): DamagePair {
    // @pal4-f32
    function magnitude(signedDelta: number): number {
        const bits = new DataView(new ArrayBuffer(4));
        bits.setFloat32(0, signedDelta);
        bits.setInt32(0, modWasm("magnitude_bits", bits.getInt32(0)));
        return bits.getFloat32(0);
    }

    // Round only at the original float stores; intermediate products use f64.
    const f = Math.fround;
    const scaled = f(input.scaling * f(input.attack_stat));
    let base = f(scaled - input.defense_stat);
    if (base < 0) base = 0;
    const product = f(interpolate(input.roll) * base);
    const adjusted = f(input.target_factor * f(input.actor_factor * product));
    const secondary = -f(input.secondary_factor * adjusted);
    let main = f((1 - input.reduction) * adjusted);
    if (input.apply_half) main = f(input.half * main);
    main = f(input.bonus + main);

    const percent = f(0.01);
    let total = 0;
    for (const e of input.elements) {
        const bonus = f(e.bonus * percent);
        const elementBonus = (f(e.defender_element) + f(e.attacker_element)) * percent + 1;
        const contribution = e.actor_factor *
            (elementBonus * (e.scaling * bonus * f(e.stat)) * interpolate(e.roll));
        total = f(total + contribution);
    }
    const signed = -f(total + main);
    // Damage is negative. Never send healing, either signed zero or the
    // secondary result through the magnitude hook.
    return {main: signed < 0 ? -magnitude(signed) : signed, secondary};
}
