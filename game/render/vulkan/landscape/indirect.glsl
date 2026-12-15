// The atlas stores an incoming RGB integral and its luminance-weighted
// directional moment. Each half is an 8x4 array of XY planes, in world metres.
const vec3 probeMin=vec3(-12.,-22.,-1.5);
const vec3 probePitch=vec3(.5);
const ivec2 probeTiles=ivec2(8,4);
const int probeSlices=32;
ivec2 sliceTile(int k){return ivec2(k%probeTiles.x,k/probeTiles.x);}

vec3 reflectedLight(sampler2D atlas,vec3 point,vec3 normal,out float sky){
    sky=.72;
    ivec2 resolution=textureSize(atlas,0);
    ivec2 plane=resolution/(probeTiles*ivec2(2,1));
    vec3 cell=(point+normal*.23-probeMin)/probePitch-.5;
    vec3 margin=min(cell,vec3(plane,probeSlices)-1.-cell);
    float w=smoothstep(0.,2.,min(margin.x,min(margin.y,margin.z)));
    if(w<=0.)return vec3(0.);
    int layer=int(floor(cell.z));
    vec2 uv0=(vec2(sliceTile(layer)*plane)+cell.xy+.5)/vec2(resolution);
    vec2 uv1=(vec2(sliceTile(layer+1)*plane)+cell.xy+.5)/vec2(resolution);
    vec4 field=mix(textureLod(atlas,uv0,0.),textureLod(atlas,uv1,0.),fract(cell.z));
    sky=mix(sky,field.a,w);
    if(f.options.w<.5)return vec3(0.);
    vec3 rgb=field.rgb;
    vec2 shift=vec2(.5,0.);
    vec3 dir=mix(textureLod(atlas,uv0+shift,0.).rgb,textureLod(atlas,uv1+shift,0.).rgb,fract(cell.z));
    // First-order clamped cosine. Normalize AFTER interpolation so that
    // dim cells cannot pull a strong bounce toward the wrong wall.
    dir/=max(.001,dot(rgb,vec3(.25,.65,.10)));
    float irradiance=clamp(.25+.56*dot(normal,dir),0.,.86);
    return w*irradiance*rgb;
}
