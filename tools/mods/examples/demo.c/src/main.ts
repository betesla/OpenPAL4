function init(): number { return 1; }
function query(value: number): number { return modService("demo.rules", "power", value); }
let count = 0;
function tick(value: number): number { return ++count + value; }
