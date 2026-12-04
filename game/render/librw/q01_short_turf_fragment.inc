R"(
#if !defined(GL2) && (!defined(GL_ES) || __VERSION__ >= 300)
uniform float p4_q01_short_turf;

float q01TurfHash(vec2 p){
    vec3 coordinates=fract(vec3(p.xyx)*vec3(.1031,.11369,.13787));
    coordinates+=dot(coordinates,coordinates.yzx+19.19);
    return fract((coordinates.x+coordinates.y)*coordinates.z);
}

float q01TurfNoise(vec2 p){
    vec2 cell=floor(p), f=fract(p);
    f=f*f*(3.0-2.0*f);
    return mix(mix(q01TurfHash(cell),q01TurfHash(cell+vec2(1,0)),f.x),
               mix(q01TurfHash(cell+vec2(0,1)),q01TurfHash(cell+vec2(1,1)),f.x),f.y);
}

struct Q01TurfSurface {
    vec3 albedo;
    vec2 lean;
};

// Derivative of the cubic value field in its own 2D coordinates. This is
// independent of triangle tessellation and does not sample neighboring pixels.
vec3 q01TurfClump(vec2 p){
    vec2 cell=floor(p), t=fract(p);
    vec2 f=t*t*(3.0-2.0*t);
    float a=q01TurfHash(cell), b=q01TurfHash(cell+vec2(1,0));
    float c=q01TurfHash(cell+vec2(0,1)), d=q01TurfHash(cell+vec2(1,1));
    vec2 lean=6.0*t*(1.0-t)*vec2(mix(b-a,d-c,f.y),mix(c-a,d-b,f.x));
    return vec3(mix(mix(a,b,f.x),mix(c,d,f.x),f.y),lean);
}

Q01TurfSurface q01ShortTurf(vec3 painted,vec3 position,vec3 normal,float strength){
    Q01TurfSurface turf=Q01TurfSurface(painted,vec2(0.0));
    vec2 ground=position.xz;
    float bedding=q01TurfNoise(ground*.049+vec2(6.0,18.5));
    vec2 nap=mat2(.87,-.50,.50,.87)*ground;
    vec2 fibers=nap*vec2(.39,.76)+bedding*vec2(2.0,-3.0);
    vec2 clumpUV=ground*.19+vec2(17.0,44.0);
    // Derivatives must run before the fragment branches on painted coverage.
    vec2 fiberFootprint=fwidth(fibers), clumpFootprint=fwidth(clumpUV);
    float green=painted.g-max(painted.r,painted.b);
    float up=normal.y*inversesqrt(max(dot(normal,normal),1.0e-8));
    bool fringe=strength<.99;
    float fringeGreen=strength<.65?smoothstep(.057,.128,green):smoothstep(.037,.104,green);
    float cover=(fringe?fringeGreen*smoothstep(.79,.94,up):
                        smoothstep(.037,.092,green)*smoothstep(.62,.86,up))*strength;
    if(cover<=0.0)return turf;

    // A quieter underlying canopy that replaces painted highlights with
    // irregular clumps. Preserve the terrain's painted large-scale variation.
    float colony=q01TurfNoise(ground*.039+vec2(9.7,21.4));
    float clumpCoverage=1.0-smoothstep(.45,1.15,max(clumpFootprint.x,clumpFootprint.y));
    vec3 clump=q01TurfClump(clumpUV);
    float clumps=mix(.5,clump.x,clumpCoverage);
    float brightness=dot(painted,vec3(.29,.58,.13));
    // The original bright green brush marks otherwise show between blades.
    // Keep large shape and value changes, soften the upper end of the pigment.
    brightness=mix(brightness,.31+.36*(brightness-.31),smoothstep(.30,.72,brightness));
    vec3 canopy=brightness*mix(vec3(.65,1.06,.54),vec3(.87,1.04,.57),
                               smoothstep(.58,.93,colony));

    // Fade sub-pixel fibers by their projected footprint, not camera motion.
    float visible=1.0-smoothstep(.44,1.18,max(fiberFootprint.x,fiberFootprint.y));
    float grain=(q01TurfNoise(fibers)-.5)*visible;
    canopy*=.87+.16*colony+.36*(clumps-.5)+.25*grain;
    turf.albedo=mix(painted,canopy,.94*cover);
    // Broad overlapping tips bend the direct diffuse, not the geometric
    // bias or sky occlusion. Filter the change as it falls below a pixel.
    turf.lean=.31*clump.yz*clumpCoverage*cover;
    return turf;
}
#endif
)"
