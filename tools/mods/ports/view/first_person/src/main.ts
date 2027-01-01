// VK exploration view. No actor transforms, target selection, input or save writes.
type V = [number, number, number];
type Pose = {eye: V; target: V; forward: V; up: V; right: V; angles: V;
             distance: number; requested_distance: number; collision: boolean};
let feet: V | null = null;
let tracking = false;
let rendering = false;
let adjusted = false;
let height = 0, advance = 0, halfWidth = 1;

function init(): number {
    height = modSetting("eyeLift");
    advance = modSetting("ahead");
    halfWidth = Math.tan(modSetting("horizontalFov") * Math.PI / 360);
    return 1;
}

function beginFollow(value: number): number {
    feet = null;
    tracking = true;
    return value;
}
function endFollow(value: number): number {
    tracking = false;
    if (value !== 0) feet = null;
    return value;
}
function forget(value: number): number {
    feet = null;
    tracking = false;
    adjusted = false;
    return value;
}
function captureFeet(token: number): number {
    if (tracking) feet = modFrame<V>(token, {op:"result"});
    return token;
}
function beginView(value: number): number {
    rendering = true;
    adjusted = false;
    return value;
}
function endView(value: number): number {
    rendering = adjusted = false;
    return value;
}
function eye(token: number): number {
    if (!rendering || !feet || modFrame<string>(token, {op:"get",index:0}) !== "0") return token;
    const pose = modFrame<Pose>(token, {op:"result"});
    const [x,y,z] = feet;
    const anchor = pose.target;
    // CameraFollow anchors the look-at point at feet.y + 1.8 * bind sphere radius.
    // A cutaway or track aimed elsewhere does not belong to this observer.
    if (Math.abs(anchor[0]-x)>0.1 || Math.abs(anchor[2]-z)>0.1 ||
        anchor[1] <= y || anchor[1]-y>400) return token;
    const f = pose.forward;
    const horizontal = Math.hypot(f[0],f[2]);
    if (!(horizontal > 0.001)) return token;
    const a = advance/horizontal;
    pose.eye = [x+f[0]*a, anchor[1]+height, z+f[2]*a];
    // Leave the camera basis and original follow/collision state untouched.
    modFrame(token, {op:"return",value:pose});
    adjusted = true;
    return token;
}
function viewWindow(token: number): number {
    if (rendering && adjusted) {
        const aspect = modFrame<number>(token, {op:"get",index:0});
        if (aspect>0 && Number.isFinite(aspect))
            modFrame(token,{op:"return",value:[halfWidth,halfWidth/aspect]});
    }
    return token;
}
