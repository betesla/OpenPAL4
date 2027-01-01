function init(): number { return modSetting("bonus"); }
function boost(value: number): number { return value + modSetting("bonus"); }
function extra(value: number): number { return value + 5; }
