#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "sun.glsl"
#include "indirect.glsl"

layout(set=1,binding=0) uniform sampler2D reflectors;
layout(set=1,binding=1) uniform sampler2D canopy;
layout(location=0) out vec4 result;

// Estimate sky visibility over a cosine-weighted upward hemisphere. The top
// layer is a height field, not a closed mesh. Treat a crown as partially
// transmitting and avoid counting the same cover once per march step.
float skyAccess(vec3 p){
    vec2 v=vec2(.8,.6);
    float obscured=0.;
    const int rays=32;
    for(int i=0;i<rays;i++){
        float u=(float(i)+.5)/float(rays);
        v=mat2(-.73736888,.67549029,-.67549029,-.73736888)*v;
        vec3 dir=vec3(v*sqrt(u),sqrt(1.-u));
        float blocked=0.;
        for(float stepDistance=1.25;stepDistance<15.;stepDistance*=2.5){
            vec3 q=p+dir*stepDistance;
            vec2 uv=canopyUV(q.xy);
            if(any(lessThan(uv,vec2(.001)))||any(greaterThan(uv,vec2(.999))))break;
            vec3 hit=textureLod(canopy,uv,0.).rgb;
            float z=(.5-solarDepth(hit.rg))*lightDepth;
            blocked=max(blocked,hit.b*smoothstep(-.22,.42,z-q.z));
        }
        obscured+=blocked;
    }
    return 1.-obscured/float(rays);
}

void main(){
    ivec2 plane=ivec2(round(1./f.flags.zw))/(probeTiles*ivec2(2,1));
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    ivec2 tile=pixel/plane;
    bool directionTile=tile.x>=probeTiles.x;
    int z=tile.y*probeTiles.x+tile.x%probeTiles.x;
    vec3 centre=probeMin+(vec3(pixel%plane,z)+.5)*probePitch;

    float access=directionTile?0.:skyAccess(centre);
    if(f.options.w<.5){result=vec4(vec3(0.),access);return;}
    vec3 solar=lightSpace(centre);
    vec2 size=vec2(textureSize(reflectors,0));
    mat3 basis=solarFrame();
    vec3 total=vec3(0.);
    vec3 moment=vec3(0.);
    // Fixed Vogel spiral: stable with camera motion. Uniform radial strata
    // have area 2*pi*r*dr; the diffuse 1/pi cancels the pi in that term.
    const int samples=96;
    const float reach=5.25;
    const float dr=reach/float(samples);
    vec2 axis=vec2(.8,.6);
    for(int i=0;i<samples;++i){
        float radius=(float(i)+.5)*dr;
        axis=mat2(-.73736888,.67549029,-.67549029,-.73736888)*axis;
        vec2 uv=solar.xy+axis*(radius/lightWidth);
        if(any(lessThan(uv,vec2(0.)))||any(greaterThanEqual(uv,vec2(1.))))continue;
        vec4 sampleValue=texelFetch(reflectors,ivec2(uv*size),0);
        float depth=solarDepth(sampleValue.rg);
        if(depth>=1.)continue;
        vec3 delta=vec3(axis*radius,(solar.z-depth)*lightDepth);
        float d2=dot(delta,delta);
        vec3 incoming=delta*inversesqrt(max(d2,.00001));
        float emission=max(0.,dot(reflectorNormal(sampleValue.a),-incoming));
        // Clamp unresolved, very near emitters. Distance falloff and local
        // receiver occlusion bound leaks; no secondary visibility ray here.
        float fade=1.-smoothstep(6.,reach*reach,d2);
        float weight=2.*radius*dr*emission*fade/(d2+.115);
        vec3 energy=reflectorColor(sampleValue.b)*weight;
        total+=energy;
        moment+=incoming*dot(energy,vec3(.25,.65,.10));
    }
    result=vec4(directionTile?basis*moment:total,access);
}
