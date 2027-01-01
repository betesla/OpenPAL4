let discoveries = 0;
function init(): number { return 1; }
function record(event: number): number {
    discoveries |= modService("world.grid", "badges", event);
    return discoveries;
}
function capture(unused: number): number { return discoveries; }
function restore(mask: number): number {
    if (mask < 0 || mask > 7) return 0;
    discoveries = mask;
    return 1;
}
