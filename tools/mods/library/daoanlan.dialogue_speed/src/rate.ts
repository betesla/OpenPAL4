// The signed clock reads the same profile value on activation. Only a
// successful receipt for the winning owner's action can change its lease.
function init(): number {
    return modSetting("enabled") ? 1 : 0;
}

function setReveal(value: number): number {
    return value === 0 || value === 1 ? value : -1;
}
