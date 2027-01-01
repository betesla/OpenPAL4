let enabled = true;

function init(): number {
    enabled = modSetting("enabled");
    return enabled ? 1 : 0;
}

function playback(value: number): number {
    enabled = value !== 0;
    return enabled ? 1 : 0;
}

type LinearPage = {
    page: number; length: number; finished: number; last: number;
    voiced: number; speaking: number; elapsedMs: number;
};

// Timing is local to each typing/reading phase. A single line of voice may
// span multiple layout pages. Closing the last page would stop that sample.
function advancePage(p: LinearPage): {confirm: number} {
    if (!enabled) return {confirm: 0};
    if (!p.finished) return {confirm: p.elapsedMs >= 400 ? 1 : 0};
    if (p.last && p.speaking) return {confirm: 0};
    const readMs = 1100 + 35 * Math.min(p.length, 60);
    return {confirm: p.elapsedMs >= readMs ? 1 : 0};
}
