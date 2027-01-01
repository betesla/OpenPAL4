let run = true;
let audio = true;
let windowLock = true;

function init(): number {
    run = modSetting("enabled");
    audio = modSetting("keep_audio");
    windowLock = modSetting("no_minimize");
    return 0;
}

function focusMode(value: number): number {
    if (value === 1 || value === -1) run = value > 0;
    if (value === 2 || value === -2) audio = value > 0;
    if (value === 3 || value === -3) windowLock = value > 0;
    return (run ? 1 : 0) | (audio ? 2 : 0) | (windowLock ? 4 : 0);
}
