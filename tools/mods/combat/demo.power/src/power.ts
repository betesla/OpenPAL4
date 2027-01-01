function init(): number { return 0; }

// @pal4-f32
function boost(value: number): number {
    return value * (100 + modSetting("percent")) / 100;
}
