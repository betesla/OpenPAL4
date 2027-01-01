// A streak gets one more pip every other strike. No framework-specific imports.
let streak = 0;
function init(): number { return 0; }
function strike(pips: number): number {
    if (pips <= 0) { streak = 0; return 0; }
    return pips + 1 + Math.floor((streak++ % 6) / 2);
}
