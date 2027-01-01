// Aither 1.0.2: suppress only the redundant request after a completed
// submission. The original port's inactive-frame guard stays intact.
let submitted = false;

function init(): number {
    submitted = false;
    return 0;
}

function begin(value: number): number {
    // All render targets, including the loading progress path. Invalidate
    // even on a failed begin: uncertain state must fall back to the player.
    submitted = false;
    return value;
}

function completed(token: number): number {
    submitted = modFrame<boolean>(token, {op:"result"}) === true;
    return token;
}

function present(token: number): number {
    if (submitted) {
        submitted = false;
        modFrame(token, {op:"return", value:null});
    } else {
        modFrame(token, {op:"next"});
    }
    return token;
}
