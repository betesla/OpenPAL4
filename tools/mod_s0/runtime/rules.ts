// Author fixture. Returning a closure must not lose its captured value.
namespace Gameplay {
    function defend(value: number): number {
        return value - 2;
    }
    function sum(value: number): number {
        return value < 2 ? value : value + sum(value - 1);
    }
    function factory(bias: number) {
        function captured(value: number): number {
            return value + bias;
        }
        return captured;
    }
    export function run(route: number, value: number): number {
        const ref = defend;
        switch (route) {
            case 0: return defend(value);
            case 1: return ref(value);
            case 2: return sum(value);
            case 3: return factory(9)(value);
            default: throw Error("unknown route");
        }
    }
}
