function init(): number { return modWasm("twice", 2); }
function power(value: number): number {
    const bias = 1;
    function adjusted(x: number): number { return x + bias; }
    const ref = adjusted;
    return modWasm("twice", ref(value));
}
