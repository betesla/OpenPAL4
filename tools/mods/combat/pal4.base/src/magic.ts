// A read-only quote, not an action. Repeat follows the original continuation
// (the already-cast spell checks MP, not the learned/forbidden lists again).
interface PlayerMagicOffer {
    role:number; magic:number; element:number; learned:number;
    forbidden:number; repeat:number; mp:number; cost:number;
}
function magicQuote(x:PlayerMagicOffer):{allowed:number;mpDelta:number} {
    const cost=x.cost;
    const access=x.repeat!==0 || (x.learned!==0 && x.forbidden===0);
    return {allowed:access && x.mp>=cost ? 1 : 0,mpDelta: -cost};
}
