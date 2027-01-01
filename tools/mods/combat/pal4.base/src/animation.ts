// Engine owns the UV dictionary, materials, playback clocks and release.
function uvBind(x:{asset:number;instance:number;material:number;slot:number;clip:number;count:number}):{clip:number} {
    return {clip:x.clip};
}
function uvPlay(x:{asset:number;instance:number;material:number;mask:number}):{speed:number;phase:number;dynamic:number} {
    return {speed:1,phase:0,dynamic:0};
}
function uvAdvance(x:{asset:number;instance:number;material:number;mask:number;time:number;duration:number;elapsed:number;speed:number}):{elapsed:number} {
    return {elapsed:x.elapsed*x.speed};
}
