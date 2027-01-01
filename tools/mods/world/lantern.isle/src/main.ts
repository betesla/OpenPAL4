// All world transitions belong to this package. The host only transports
// commands and reads the fields and tile overlays selected here.
let x = 1;
let y = 1;
let hp = 12;
let foe = 9;
let light = 0;
let mode = 0;
let message = 0;

function init(): number { return 1; }
function startWorld(version: number): number { return version === 1 ? 1 : 0; }
function walkable(cell: number): number {
    const col = cell % 9;
    const row = (cell / 9) | 0;
    return col >= 1 && col <= 7 && row >= 1 && row <= 3 &&
        (row !== 2 || col === 1 || col === 7) ? 1 : 0;
}
function command(op: number): number {
    if (mode === 2 || mode === 3) return message;
    if (mode === 1) {
        if (op !== 6) return message;
        foe -= light ? 3 : 1;
        if (foe <= 0) {
            foe = 0;
            mode = 0;
            message = 5;
        } else {
            hp -= 3;
            mode = hp === 0 ? 3 : 1;
            message = hp === 0 ? 6 : 4;
        }
        return message;
    }
    if (op === 5) {
        if (x === 3 && y === 1) {
            message = light ? 10 : 2;
            light = 1;
        } else if (x === 7 && y === 3) {
            message = foe === 0 ? 8 : 7;
            if (foe === 0) mode = 2;
        } else message = 9;
    } else if (op >= 1 && op <= 4) {
        const nx = x + (op === 1 ? 1 : op === 2 ? -1 : 0);
        const ny = y + (op === 3 ? -1 : op === 4 ? 1 : 0);
        if (!walkable(nx + ny * 9)) return message = 1;
        x = nx;
        y = ny;
        message = light ? 10 : 0;
        if (x === 4 && y === 3 && foe > 0) {
            mode = 1;
            message = 3;
        }
    }
    return message;
}
function field(index: number): number {
    return index === 0 ? x : index === 1 ? y : index === 2 ? hp : index === 3 ? foe :
        index === 4 ? light : index === 5 ? mode : message;
}
function tile(cell: number): number {
    return (cell === 12 && light === 1) || (cell === 31 && foe === 0) ? 46 : 0;
}
function badges(unused: number): number {
    return light | (foe === 0 ? 2 : 0) | (mode === 2 ? 4 : 0);
}
function capture(unused: number): number {
    return x | (y << 4) | (hp << 6) | (foe << 10) | (light << 14) | (mode << 15) | (message << 17);
}
function restore(bits: number): number {
    const nx = bits & 15;
    const ny = (bits >> 4) & 3;
    const health = (bits >> 6) & 15;
    const enemy = (bits >> 10) & 15;
    const lamp = (bits >> 14) & 1;
    const state = (bits >> 15) & 3;
    const text = (bits >> 17) & 15;
    if (bits < 0 || bits >> 21 || nx > 7 || !walkable(nx + ny * 9) ||
        health > 12 || health % 3 || enemy > 9 || text > 10 ||
        (health === 0) !== (state === 3) ||
        ((state === 1 || state === 3) !== (nx === 4 && ny === 3 && enemy > 0)) ||
        (state === 2 && (nx !== 7 || ny !== 3 || enemy !== 0))) return 0;
    x = nx; y = ny; hp = health; foe = enemy; light = lamp; mode = state; message = text;
    return 1;
}
