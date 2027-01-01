// Portable public contracts. All RNG and actor/catalog reads take place once
// in the engine. No actor IDs, platform addresses or JS globals hold state.
interface ElementStep {
    index:number; total:number; stat:number; bonus:number; factor:number;
    attack:number; defense:number; roll:number; actor:number;
}
function elementStep(x:ElementStep):{total:number} {
    const f=Math.fround;
    const element=(x.defense+x.attack)*f(0.01)+1;
    const contribution=x.actor*(element*(x.factor*x.bonus*x.stat)*x.roll);
    return {total:f(x.total+contribution)};
}

interface SkillInput {
    stat:number; multiplier:number; factor:number; attack:number; defense:number;
    element:number; roll:number; actor:number; reduction:number; second:number; half:number;
}
function skillDamage(x:SkillInput):DamagePair {
    const f=Math.fround;
    const base=f(x.factor*f(x.stat*x.multiplier));
    const elemental=f(((x.defense+x.attack)*f(0.01)+1)*base);
    const random=f(x.roll*elemental);
    const product=f(x.actor*(random<0 ? 0 : random));
    return {main:-f(x.half*f(f(1-x.reduction)*product)),secondary:-f(x.second*product)};
}

interface MagicInput {
    attack:number; scaling:number; defense:number; multiplier:number; actor:number;
    target:number; second:number; reduction:number; half:number; bonus:number;
}
function scaledDamage(x:MagicInput):DamagePair {
    const f=Math.fround;
    const delta=f(f(x.scaling*x.attack)-x.defense);
    const product=f(x.actor*f(x.multiplier*(delta<0 ? 0 : delta)));
    const adjusted=f(x.target*product);
    return {main:f(x.bonus+f(x.half*f((1-x.reduction)*adjusted))),secondary:-f(x.second*adjusted)};
}
function magicDamage(x:MagicInput):DamagePair {
    const result=scaledDamage(x);
    return {main:-result.main,secondary:result.secondary};
}
interface ExtendedInput extends MagicInput { elements:number; }
function extendedDamage(x:ExtendedInput):DamagePair {
    const result=scaledDamage(x);
    return {main:-Math.fround(x.elements+result.main),secondary:result.secondary};
}
