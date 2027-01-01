// Input and output use world units per second × 1,000. Never write the
// controller's base speed: toggling off must immediately undo this layer only.
let active = true;
let mode = 150;

function init(): number {
    active = modSetting("enabled");
    mode = 150;
    if (speedMode(modSetting("speed")) < 0) throw new Error("Unsupported movement preset");
    return active ? mode : 0;
}

function speedPower(value: number): number {
    active = value !== 0;
    return active ? mode : 0;
}

function speedMode(value: number): number {
    switch (value) {
        case 125: case 150: case 200: case 300: case 400:
        case 510: case 1020:
            mode = value;
            break;
        default:
            return -1; // invalid command, preserve the active preset
    }
    return mode;
}

function mapSpeed(current: number): number {
    if (!active || current <= 0) return current;
    if (mode === 510 || mode === 1020) return mode * 1000;
    return Math.min(10000000, Math.round(current * mode / 100));
}
