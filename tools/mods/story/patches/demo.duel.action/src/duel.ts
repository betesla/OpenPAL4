// The host only acts on a nonzero receipt. No save writes or combat simulation.
let lastOutcome = -3;
function init(): number { return lastOutcome; }
function beginDuel(value: number): number { return value === 1 ? 1 : 0; }
function cancelDuel(value: number): number { return value === 1 ? 1 : 0; }
function duelFinished(outcome: number): number {
    lastOutcome = outcome;
    return lastOutcome;
}
function lastDuel(unused: number): number { return lastOutcome; }
