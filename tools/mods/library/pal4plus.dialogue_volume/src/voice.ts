// Multiplies only the live dialogue sample gain. Never touches the music,
// saved mixer levels, manual mute or transient focus state.
let percent = 100;

function init(): number {
    percent = modSetting("volume");
    return percent;
}

function adjust(delta: number): number {
    if (delta === 0) return init();
    percent = Math.max(0, Math.min(300, percent + delta));
    return percent;
}

function level(unused: number): number { return percent; }

function gain(token: number): number {
    const current = modFrame<number>(token, {op: "result"});
    if (current > 0 && percent !== 100)
        modFrame(token, {op: "return", value: Math.min(3, current * percent / 100)});
    return token;
}
