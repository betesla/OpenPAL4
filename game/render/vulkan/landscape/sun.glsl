// All passes, including reflections and the world-space light field, use
// one orthonormal basis. Its origin stays fixed as the camera moves.
const vec3 lightCentre=vec3(0.,-6.,4.);
const float lightWidth=36.;
const float lightDepth=80.;
// Cached sky coverage sees the entire probe region plus a border. Unlike the
// solar capture it never follows changes of sunlight direction.
const float canopySpan=44.;
const vec2 canopyCentre=vec2(0.,-8.);
vec2 canopyUV(vec2 xy){return .5+(xy-canopyCentre)/canopySpan;}
vec3 sunDirection(){
    return vec3(f.options.yz,sqrt(max(0.,1.-dot(f.options.yz,f.options.yz))));
}
mat3 solarFrame(){
    vec3 s=sunDirection();
    vec3 x=normalize(vec3(-s.y,s.x,0.));
    return mat3(x,cross(s,x),s);
}
vec3 lightSpace(vec3 p){
    vec3 v=(p-lightCentre)*solarFrame();
    return .5+v/vec3(lightWidth,lightWidth,-lightDepth);
}
float solarDepth(vec2 rg){return dot(rg,vec2(1.,1./255.));}
vec3 sunlightRGB(){
    float noon=smoothstep(.35,.95,sunDirection().z);
    return mix(vec3(1.,.698,.386),vec3(1.,.934,.823),noon)*mix(3.15,3.69,noon);
}

// A 4096-square reflective shadow map. Preserve the full 16-bit distance
// in RG. BA carry sqrt RGB332 reflectance and a 4+4 bit hemisphere normal.
// Cosine-weighted projected area is implicit in the light-space footprint.
vec2 packReflector(vec3 rho,vec3 n){
    vec3 c=round(sqrt(clamp(rho/.55,0.,1.))*vec3(7.,7.,3.));
    vec3 q=n*solarFrame();
    if(q.z<0.)q=-q;
    vec2 hemi=round(clamp(.5+.5*q.xy/(1.+q.z),0.,1.)*15.);
    return vec2(dot(c,vec3(32.,4.,1.)),dot(hemi,vec2(16.,1.)))/255.;
}
vec3 reflectorColor(float b){
    int value=int(b*255.+.5);
    vec3 rgb=vec3(value>>5,(value>>2)&7,value&3)/vec3(7.,7.,3.);
    return rgb*rgb*.55;
}
vec3 reflectorNormal(float a){
    int value=int(a*255.+.5);
    vec2 p=vec2(value>>4,value&15)*(2./15.)-1.;
    float p2=dot(p,p);
    return vec3(2.*p,max(0.,1.-p2))/(1.+p2);
}
