R"(
// Both native and instanced cards grade the unlit PNG sample. Hold luma,
// and favor green foliage over similarly bright petals or brown stems.
vec3 q01GroundFloraColor(vec3 rgb){
    const vec3 luma=vec3(0.2126,0.7152,0.0722);
    float greenExcess=(rgb.g-max(rgb.r,rgb.b))/max(dot(rgb,luma),0.09);
    float tissue=smoothstep(0.06,0.21,greenExcess);
    float redShift=0.55*max(rgb.r-rgb.b,0.0)*tissue;
    float blueShift=0.30*redShift;
    float greenShift=(luma.r*redShift-luma.b*blueShift)/luma.g;
    return rgb+vec3(-redShift,greenShift,blueShift);
}
)"
