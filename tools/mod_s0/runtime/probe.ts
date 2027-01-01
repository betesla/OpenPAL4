// Trusted probe driver; never part of an author's gameplay source.
type Point = {id: number; name: string; source: string; line: number};
declare const catalog: Point[];
declare function invokeWasm(id: number, first: number, second: number): number;
let enabled = false;
let rejectNext = false;
const trace: {id: number; input: number; original: number; result: number}[] = [];
function onTsReturn(id: number, input: number, original: number): number {
    if (!enabled) return original;
    const result = invokeWasm(id, input, original);
    trace.push({id, input, original, result});
    return result;
}
function onWasmReturn(id: number, input: number, original: number): number {
    if (!enabled) return original;
    if (rejectNext) {
        rejectNext = false;
        throw Error("deliberate bad handler");
    }
    const result = original * 2 + id;
    trace.push({id, input, original, result});
    return result;
}

function collect(): number[] {
    return [0, 1, 2, 3].map(r => Gameplay.run(r, r === 2 ? 3 : 12))
        .concat([0, 1, 2].map(r => invokeWasm(0, r, r === 2 ? 3 : 12)));
}

// Called after each attempted swap. A rejected candidate must not reset
// the counter or change either language's answer in the active instance.
let calls = 0;
function pulse(): string {
    enabled = true;
    try {
        return JSON.stringify([++calls, Gameplay.run(0, 12), invokeWasm(0, 0, 12)]);
    } finally {
        enabled = false;
    }
}

function verify(): string {
    const baseline = collect();
    enabled = true;
    const hooked = collect();
    rejectNext = true;
    let rejected = false;
    try { invokeWasm(0, 0, 12); }
    catch (error) { rejected = String(error).includes("TS observer rejected result"); }
    if (!rejected || rejectNext) throw Error("bad handler not rejected");
    const recovered = invokeWasm(0, 0, 12);
    enabled = false;
    const restored = collect();
    return JSON.stringify({catalog, baseline, hooked, trace, rejected, recovered, restored});
}
verify();
