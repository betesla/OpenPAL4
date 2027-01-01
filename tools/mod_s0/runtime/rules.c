// Author fixture: no exported legacy helpers and no explicit hook calls.
static int armor(int value) {
    return value - 3;
}
static int chain(int value) {
    return value < 2 ? value : value + chain(value - 1);
}
int dispatch(int route, int value) {
    int (*volatile ref)(int) = armor;
    switch (route) {
    case 0: return armor(value);
    case 1: return ref(value);
    case 2: return chain(value);
    default: __builtin_trap();
    }
}
// Wasm observer for a private TS result.
int ts_hook(int id, int input, int original) {
    return original + 10 + id + input;
}
